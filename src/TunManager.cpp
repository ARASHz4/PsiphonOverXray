#include "TunManager.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>

#include "ProcessManager.h"
#include "RegionCatalog.h"
#include "SingBoxConfigBuilder.h"

TunManager::TunManager(ProcessManager *proc, const QString &supportDir, QObject *parent)
    : QObject(parent), m_proc(proc), m_supportDir(supportDir)
{
    // Fallback backend (DNS/interface queries only) until AppController
    // hands over ProcessManager's shared backend via setTunBackend().
    m_backend = createTunBackend(&m_fallbackState, supportDir, [](const QString &) {}, []() {});
    m_ownsBackend = true;
    m_backend->setLogFn([this](const QString &line) { emit logLine(line); });
}

TunManager::~TunManager()
{
    if (m_ownsBackend)
        delete m_backend;
}

void TunManager::setTunBackend(TunBackend *backend)
{
    if (!backend || backend == m_backend)
        return;
    if (m_ownsBackend)
        delete m_backend;
    m_ownsBackend = false;
    m_backend = backend;
    m_backend->setLogFn([this](const QString &line) { emit logLine(line); });
}

void TunManager::setMode(bool on)
{
    if (m_mode == on)
        return;
    m_mode = on;
    emit stateChanged();
}

void TunManager::setEngine(const QString &engine)
{
    const QString normalized = (engine == QStringLiteral("tun2proxy")) ? engine : QStringLiteral("singbox");
    if (m_engine == normalized)
        return;
    m_engine = normalized;
    emit stateChanged();
}

void TunManager::stopPreCore()
{
    m_proc->stopTun();
    QFile::remove(m_supportDir + QStringLiteral("/tun.pid"));
    removeInterfaceDns();
}

void TunManager::cleanupAfterStop()
{
    removeInterfaceDns();
    restoreLegacyDns(true);
    if (m_backend)
        m_backend->restoreSystemDnsSnapshot();
}

void TunManager::recoverOnStartup()
{
    if (!m_proc->tunRunning()) {
        restoreLegacyDns(false);
        removeInterfaceDns();
        if (m_backend)
            m_backend->restoreSystemDnsSnapshot();
    }
}

QString TunManager::defaultInterfaceName() const
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (!m_cachedDefaultIface.isEmpty() && now - m_defaultIfaceCacheMs < 60000)
        return m_cachedDefaultIface;
    const QString iface = m_backend ? m_backend->defaultInterfaceName() : QString();
    if (!iface.isEmpty()) {
        m_cachedDefaultIface = iface;
        m_defaultIfaceCacheMs = now;
    }
    return iface;
}

void TunManager::injectBind(QJsonObject &outbound, CoreEngine engine) const
{
    const QString iface = defaultInterfaceName();
    if (iface.isEmpty())
        return;
    if (engine == CoreEngine::SingBox) {
        outbound.insert(QStringLiteral("bind_interface"), iface);
    } else {
        QJsonObject ss = outbound.value(QStringLiteral("streamSettings")).toObject();
        QJsonObject sockopt = ss.value(QStringLiteral("sockopt")).toObject();
        sockopt.insert(QStringLiteral("interface"), iface);
        ss.insert(QStringLiteral("sockopt"), sockopt);
        outbound.insert(QStringLiteral("streamSettings"), ss);
    }
}

void TunManager::applyInterfaceDns()
{
    if (!m_backend)
        return;
    // tun2proxy mode must not touch system DNS in any form: no scoped
    // per-interface DNS either. Its virtual DNS intercepts port-53 traffic
    // routed into the tunnel (default route installed by the backend) and
    // answers with fake-pool IPs, so client resolution works without
    // pointing the resolver anywhere. (The engine-side forced resolver and
    // server-IP pinning handle the engine's own lookups.)
    if (m_engine == QStringLiteral("tun2proxy"))
        return;
    // sing-box pre-core hijacks port 53 at its tunnel address (172.28.0.2);
    // point the scoped resolver there so queries enter the tunnel.
    m_backend->setDnsServerAddress(QStringLiteral("172.28.0.2"));
    m_backend->applyInterfaceDns();
}

void TunManager::removeInterfaceDns()
{
    if (m_backend)
        m_backend->removeInterfaceDns();
}

void TunManager::restoreLegacyDns(bool allowElevatedFallback)
{
    if (m_backend)
        m_backend->restoreLegacyDns(allowElevatedFallback);
}

bool TunManager::startPreCore(bool psiphonActive)
{
    if (!m_mode)
        return true;
    if (m_proc->tunRunning())
        return true;
    const QString bin = m_proc->findBinary(QStringLiteral("sing-box"));
    if (bin.isEmpty()) {
        emit logLine(tr("sing-box binary not found for TUN."));
        return false;
    }
    // Another tunnel/VPN owning the default route (e.g. a second utun from
    // another client) fights our auto_route routes and blackholes traffic.
    // Fail loudly (caller rolls back to system proxy) instead of silently.
    if (m_backend) {
        const QString foreign = m_backend->foreignTunInterface();
        if (!foreign.isEmpty()) {
            emit logLine(tr("Another TUN/VPN is active (%1); turn it off first.").arg(foreign));
            emit errorOccurred(tr("Another TUN/VPN (%1) is active and conflicts with this tunnel; turn it off first.").arg(foreign));
            return false;
        }
    }
    if (m_engine == QStringLiteral("tun2proxy")) {
        const QString bin2 = m_proc->findBinary(QStringLiteral("tun2proxy"));
        if (bin2.isEmpty()) {
            emit logLine(tr("tun2proxy binary not found for TUN."));
            emit errorOccurred(tr("The tun2proxy binary is missing; install it (brew install tun2proxy) or place a tun2proxy binary in the app Resources folder and rebuild."));
            return false;
        }
        emit logLine(tr("Starting tun2proxy — administrator approval required..."));
        QString sudoErr2;
        bool helperPrompted2 = false;
        if (m_proc->ensureTunSudoers(bin2, sudoErr2, &helperPrompted2))
            emit logLine(tr("Password-less TUN helper is ready."));
        else
            emit logLine(tr("TUN helper setup failed (%1); continuing with per-launch prompt.").arg(sudoErr2));
        const int port = psiphonActive ? RegionCatalog::kPsiphonSocksPort
                                                                    : RegionCatalog::kXraySocksPort;
        QString err2;
        if (!m_proc->startTun2Proxy(bin2, port, m_supportDir + QStringLiteral("/tun-core.log"), err2, !helperPrompted2)) {
            emit logLine(tr("tun2proxy failed to start: %1").arg(err2));
            return false;
        }
        QFile pidFile2(m_supportDir + QStringLiteral("/tun.pid"));
        if (pidFile2.open(QIODevice::WriteOnly | QIODevice::Truncate))
            pidFile2.write(QByteArray::number(m_proc->tunPid()));
        emit logLine(tr("TUN mode on (tun2proxy)."));
        applyInterfaceDns();
        return true;
    }
    const QString cfgPath = m_supportDir + QStringLiteral("/tun-pre-config.json");
    const QJsonObject cfg = SingBoxConfigBuilder::buildTun(RegionCatalog::kXraySocksPort,
                                                           RegionCatalog::kPsiphonSocksPort,
                                                           RegionCatalog::kTunApiPort,
                                                           defaultInterfaceName());
    QFile f(cfgPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        emit logLine(tr("Cannot write TUN config."));
        return false;
    }
    f.write(QJsonDocument(cfg).toJson(QJsonDocument::Indented));
    f.close();

    emit logLine(tr("Starting TUN core — administrator approval required..."));
    // One-time setup (first TUN use only, macOS): installs the root-owned
    // sing-box copy + NOPASSWD sudoers rule so later TUN start/stop never
    // prompt. On other platforms ensureTunSudoers is a no-op error and the
    // per-launch elevated path (pkexec/UAC) is used. On failure we simply
    // fall back to the per-launch elevated path.
    QString sudoErr;
    bool helperPrompted = false;
    if (m_proc->ensureTunSudoers(bin, sudoErr, &helperPrompted))
        emit logLine(tr("Password-less TUN helper is ready."));
    else
        emit logLine(tr("TUN helper setup failed (%1); continuing with per-launch prompt.").arg(sudoErr));
    QString err;
    if (!m_proc->startTun(bin, cfgPath, m_supportDir + QStringLiteral("/tun-core.log"), err, !helperPrompted)) {
        emit logLine(tr("TUN failed to start: %1").arg(err));
        return false;
    }
    QFile pidFile(m_supportDir + QStringLiteral("/tun.pid"));
    if (pidFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
        pidFile.write(QByteArray::number(m_proc->tunPid()));
    emit logLine(tr("TUN mode on — all system traffic is tunnelled."));
    applyInterfaceDns();
    applySelector(psiphonActive);
    return true;
}

void TunManager::applySelector(bool psiphonActive)
{
    if (!m_proc->tunRunning() || m_engine != QStringLiteral("singbox"))
        return;
    const QByteArray name = psiphonActive
                                ? QByteArrayLiteral("psiphon")
                                : QByteArrayLiteral("engine");
    auto send = [this, name]() {
        auto *nam = new QNetworkAccessManager(this);
        QNetworkRequest req(QUrl(QStringLiteral("http://127.0.0.1:%1/proxies/proxy")
                                    .arg(RegionCatalog::kTunApiPort)));
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        QJsonObject body;
        body.insert(QStringLiteral("name"), QString::fromLatin1(name));
        auto *reply = nam->put(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
        connect(reply, &QNetworkReply::finished, nam, [nam, reply]() {
            reply->deleteLater();
            nam->deleteLater();
        });
    };
    send();
    QTimer::singleShot(1500, this, send);
}
