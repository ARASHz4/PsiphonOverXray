#include "SingBoxTunnel.h"

#include <QFile>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>

#include "ProcessManager.h"
#include "RegionCatalog.h"
#include "SingBoxConfigBuilder.h"
#include "TunBackend.h"

bool SingBoxTunnel::start(bool psiphonActive)
{
    const QString bin = m_proc->findBinary(QStringLiteral("sing-box"));
    if (bin.isEmpty()) {
        logLine(trTun("sing-box binary not found for TUN."));
        return false;
    }
    if (checkForeignConflict())
        return false;

    const QString cfgPath = m_supportDir + QStringLiteral("/tun-pre-config.json");
    const QJsonObject cfg = SingBoxConfigBuilder::buildTun(RegionCatalog::kXraySocksPort,
                                                           RegionCatalog::kPsiphonSocksPort,
                                                           RegionCatalog::kTunApiPort,
                                                           m_backend ? m_backend->defaultInterfaceName() : QString());
    QFile f(cfgPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        logLine(trTun("Cannot write TUN config."));
        return false;
    }
    f.write(QJsonDocument(cfg).toJson(QJsonDocument::Indented));
    f.close();

    logLine(trTun("Starting TUN core — administrator approval required..."));
    // One-time setup (first TUN use only, macOS): installs the root-owned
    // sing-box copy + NOPASSWD sudoers rule so later TUN start/stop never
    // prompt. On other platforms ensureTunSudoers is a no-op error and the
    // per-launch elevated path (pkexec/UAC) is used. On failure we simply
    // fall back to the per-launch elevated path.
    QString sudoErr;
    bool helperPrompted = false;
    if (m_proc->ensureTunSudoers(bin, sudoErr, &helperPrompted))
        logLine(trTun("Password-less TUN helper is ready."));
    else
        logLine(trTun("TUN helper setup failed (%1); continuing with per-launch prompt.").arg(sudoErr));
    QString err;
    if (!m_proc->startTun(bin, cfgPath, m_supportDir + QStringLiteral("/tun-core.log"), err, !helperPrompted)) {
        logLine(trTun("TUN failed to start: %1").arg(err));
        return false;
    }
    writePidFile();
    logLine(trTun("TUN mode on — all system traffic is tunnelled."));
    // Do not rely solely on sing-box auto_route for capture: explicitly
    // install the default route via the tunnel gateway (macOS). If that
    // fails, auto_route may still capture — warn and continue.
    if (m_backend) {
        QString routeErr;
        if (!m_backend->setupDefaultRoutes(routeErr))
            logLine(trTun("TUN route setup failed (%1); relying on sing-box auto_route.").arg(routeErr));
    }
    applyScopedDns();
    applySelector(psiphonActive);
    return true;
}

void SingBoxTunnel::stop()
{
    m_proc->stopTun();
    if (m_backend)
        m_backend->removeDefaultRoutes();
    QFile::remove(m_supportDir + QStringLiteral("/tun.pid"));
    if (m_backend)
        m_backend->removeInterfaceDns();
}

void SingBoxTunnel::applyScopedDns()
{
    if (!m_backend)
        return;
    // The sing-box pre-core hijacks port 53 at its tunnel address
    // (172.28.0.2); point the scoped resolver there so queries enter the
    // tunnel. This is per-interface dynamic-store state only (removed on
    // stop), never the Wi-Fi service DNS.
    m_backend->setDnsServerAddress(QStringLiteral("172.28.0.2"));
    m_backend->applyInterfaceDns();
}

void SingBoxTunnel::applySelector(bool psiphonActive)
{
    if (!m_proc->tunRunning())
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
