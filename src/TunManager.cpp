#include "TunManager.h"

#include <QFile>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>

#include "ProcessManager.h"
#include "RegionCatalog.h"
#include "SingBoxConfigBuilder.h"

namespace {
const QRegularExpression kDefaultIfaceRe(QStringLiteral("interface:\\s*(\\S+)"));
} // namespace

TunManager::TunManager(ProcessManager *proc, const QString &supportDir, QObject *parent)
    : QObject(parent), m_proc(proc), m_supportDir(supportDir)
{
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
}

void TunManager::recoverOnStartup()
{
    if (!m_proc->tunRunning()) {
        restoreLegacyDns(false);
        removeInterfaceDns();
    }
}

QString TunManager::defaultInterfaceName() const
{
#if defined(Q_OS_MACOS)
    // Prefer the Wi-Fi device (e.g. en0): binding the engine outbound to the
    // physical interface keeps its own traffic out of the TUN utun (loop
    // protection, same anti-loop idea).
    QProcess proc;
    proc.start(QStringLiteral("/usr/sbin/networksetup"), {QStringLiteral("-listallhardwareports")});
    if (proc.waitForFinished(3000)) {
        const QStringList lines = QString::fromUtf8(proc.readAllStandardOutput()).split(QLatin1Char('\n'));
        QString currentPort;
        for (const QString &line : lines) {
            const QString t = line.trimmed();
            if (t.startsWith(QStringLiteral("Hardware Port:")))
                currentPort = t.mid(QStringLiteral("Hardware Port:").size()).trimmed();
            else if (currentPort == QStringLiteral("Wi-Fi") && t.startsWith(QStringLiteral("Device:"))) {
                const QString dev = t.mid(QStringLiteral("Device:").size()).trimmed();
                if (!dev.isEmpty())
                    return dev;
            }
        }
    }
    QProcess route;
    route.start(QStringLiteral("/sbin/route"), {QStringLiteral("-n"), QStringLiteral("get"), QStringLiteral("default")});
    if (route.waitForFinished(3000)) {
        const auto &re = kDefaultIfaceRe;
        const auto m = re.match(QString::fromUtf8(route.readAllStandardOutput()));
        if (m.hasMatch())
            return m.captured(1);
    }
#endif
    return QString();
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

QString TunManager::tunDnsServiceName() const
{
    QProcess proc;
    proc.start(QStringLiteral("/usr/sbin/networksetup"), {QStringLiteral("-listallnetworkservices")});
    if (proc.waitForFinished(3000)) {
        const QStringList lines = QString::fromUtf8(proc.readAllStandardOutput()).split(QLatin1Char('\n'));
        QString first;
        for (const QString &line : lines) {
            const QString s = line.trimmed();
            if (s.isEmpty() || s.startsWith(QLatin1Char('*')))
                continue;
            if (s == QStringLiteral("Wi-Fi"))
                return s;
            if (first.isEmpty())
                first = s;
        }
        if (!first.isEmpty())
            return first;
    }
    return QStringLiteral("Wi-Fi");
}

QString TunManager::tunDnsBackupPath() const
{
    return m_supportDir + QStringLiteral("/tun-dns-backup.txt");
}

static bool runSudoNetworksetupDns(const QStringList &args)
{
    QProcess proc;
    QStringList full{QStringLiteral("-n"), QStringLiteral("/usr/sbin/networksetup")};
    full += args;
    proc.start(QStringLiteral("/usr/bin/sudo"), full);
    return proc.waitForStarted(3000) && proc.waitForFinished(5000) && proc.exitCode() == 0;
}

static bool runSudoScutil(const QString &script)
{
    QProcess proc;
    proc.start(QStringLiteral("/usr/bin/sudo"), {QStringLiteral("-n"), QStringLiteral("/usr/sbin/scutil")});
    if (!proc.waitForStarted(3000))
        return false;
    proc.write(script.toUtf8());
    proc.closeWriteChannel();
    return proc.waitForFinished(5000) && proc.exitCode() == 0;
}

void TunManager::applyInterfaceDns()
{
    // Per-interface DNS on the tunnel interface itself (dynamic store):
    // the system resolver then prefers the tunnel DNS for its queries,
    // without touching the Wi-Fi service DNS at all. This is the same
    // mechanism other TUN clients use on macOS; scoped queries to the
    // LAN resolver on en0 are what used to leak.
    const QString script = QStringLiteral(
        "d.init\n"
        "d.add ServerAddresses * 172.28.0.2\n"
        "set State:/Network/Interface/utun100/DNS\n"
        "quit\n");
    if (runSudoScutil(script))
        emit logLine(tr("Tunnel interface DNS set (172.28.0.2)."));
    else
        emit logLine(tr("Could not set tunnel interface DNS; DNS may leak."));
}

void TunManager::removeInterfaceDns()
{
    const QString script = QStringLiteral("remove State:/Network/Interface/utun100/DNS\nquit\n");
    runSudoScutil(script);
}

void TunManager::restoreLegacyDns(bool allowElevatedFallback)
{
    QFile bf(tunDnsBackupPath());
    if (!bf.open(QIODevice::ReadOnly))
        return;
    const QString content = QString::fromUtf8(bf.readAll());
    bf.close();
    QFile::remove(tunDnsBackupPath());
    const QString service = tunDnsServiceName();
    QStringList args{QStringLiteral("-setdnsservers"), service};
    const QStringList savedLines = content.split(QLatin1Char('\n'));
    for (const QString &line : std::as_const(savedLines)) {
        const QString s = line.trimmed();
        if (!s.isEmpty())
            args.append(s);
    }
    // No saved servers (DHCP was in use): `-setdnsservers <service>` with
    // no addresses is an ERROR on current macOS ("amount of parameters
    // was not correct") — the reset token is the literal word `empty`.
    if (args.size() == 2)
        args.append(QStringLiteral("empty"));
    if (runSudoNetworksetupDns(args)) {
        emit logLine(tr("System DNS restored."));
        return;
    }
    if (!allowElevatedFallback)
        return;
    // Fallback: one elevated prompt (helper not installed).
    QStringList parts{QStringLiteral("/usr/sbin/networksetup -setdnsservers")};
    auto quoted = [](const QString &s) {
        QString c = s;
        c.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
        return QStringLiteral("'%1'").arg(c);
    };
    parts.append(quoted(service));
    for (int i = 2; i < args.size(); ++i)
        parts.append(quoted(args.at(i)));
    const QString script = QStringLiteral("do shell script \"%1\" with administrator privileges").arg(parts.join(QLatin1Char(' ')));
    QProcess proc;
    proc.start(QStringLiteral("/usr/bin/osascript"), {QStringLiteral("-e"), script});
    if (proc.waitForStarted(3000) && proc.waitForFinished(120000) && proc.exitCode() == 0)
        emit logLine(tr("System DNS restored."));
    else
        emit logLine(tr("Failed to restore system DNS."));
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
    {
        QProcess route;
        route.start(QStringLiteral("/sbin/route"), {QStringLiteral("-n"), QStringLiteral("get"), QStringLiteral("default")});
        if (route.waitForFinished(3000)) {
            const auto &re = kDefaultIfaceRe;
            const auto m = re.match(QString::fromUtf8(route.readAllStandardOutput()));
            if (m.hasMatch()) {
                const QString iface = m.captured(1);
                if (iface.startsWith(QStringLiteral("utun")) && iface != QStringLiteral("utun100")) {
                    emit logLine(tr("Another TUN/VPN is active (%1); turn it off first.").arg(iface));
                    emit errorOccurred(tr("Another TUN/VPN (%1) is active and conflicts with this tunnel; turn it off first.").arg(iface));
                    return false;
                }
            }
        }
    }
    if (m_engine == QStringLiteral("tun2proxy")) {
        const QString bin2 = m_proc->findBinary(QStringLiteral("tun2proxy"));
        if (bin2.isEmpty()) {
            emit logLine(tr("tun2proxy binary not found for TUN."));
            emit errorOccurred(tr("The tun2proxy binary is missing from the app Resources folder; place it there and rebuild."));
            return false;
        }
        emit logLine(tr("Starting tun2proxy — administrator approval required..."));
        QString sudoErr2;
        if (m_proc->ensureTunSudoers(bin2, sudoErr2))
            emit logLine(tr("Password-less TUN helper is ready."));
        else
            emit logLine(tr("TUN helper setup failed (%1); continuing with per-launch prompt.").arg(sudoErr2));
        QString pamErr2;
        if (!m_proc->ensurePamTid(pamErr2))
            emit logLine(tr("Enabling Touch ID for sudo failed (%1).").arg(pamErr2));
        const int port = psiphonActive ? RegionCatalog::kPsiphonSocksPort
                                                                    : RegionCatalog::kXraySocksPort;
        QString err2;
        if (!m_proc->startTun2Proxy(bin2, port, m_supportDir + QStringLiteral("/tun-core.log"), err2)) {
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
    // One-time setup (first TUN use only): installs the root-owned sing-box
    // copy + NOPASSWD sudoers rule so later TUN start/stop never prompt.
    // On failure we simply fall back to the per-launch elevated path.
    QString sudoErr;
    if (m_proc->ensureTunSudoers(bin, sudoErr))
        emit logLine(tr("Password-less TUN helper is ready."));
    else
        emit logLine(tr("TUN helper setup failed (%1); continuing with per-launch prompt.").arg(sudoErr));
    QString pamErr;
    if (!m_proc->ensurePamTid(pamErr))
        emit logLine(tr("Enabling Touch ID for sudo failed (%1).").arg(pamErr));
    QString err;
    if (!m_proc->startTun(bin, cfgPath, m_supportDir + QStringLiteral("/tun-core.log"), err)) {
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

