#include "TunManager.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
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

#if defined(Q_OS_WIN)
#include <windows.h>
#endif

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
#elif defined(Q_OS_LINUX)
    // Default-route device (e.g. wlan0/eth0): binding the engine outbound
    // to it keeps its own egress out of the TUN interface (anti-loop).
    QProcess ip;
    ip.start(QStringLiteral("/usr/bin/ip"), {QStringLiteral("-4"), QStringLiteral("route"),
                                             QStringLiteral("show"), QStringLiteral("default")});
    if (ip.waitForFinished(3000)) {
        static const QRegularExpression re(QStringLiteral("\\bdev\\s+(\\S+)"));
        const auto m = re.match(QString::fromUtf8(ip.readAllStandardOutput()));
        if (m.hasMatch())
            return m.captured(1);
    }
#elif defined(Q_OS_WIN)
    // Default-route adapter alias (e.g. "Wi-Fi"): same anti-loop bind.
    QProcess ps;
    ps.start(QStringLiteral("powershell.exe"),
             {QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"), QStringLiteral("-Command"),
              QStringLiteral("(Get-NetRoute -DestinationPrefix '0.0.0.0/0' | Sort-Object RouteMetric "
                             "| Select-Object -First 1 -ExpandProperty InterfaceAlias)")});
    if (ps.waitForFinished(10000)) {
        const QString alias = QString::fromUtf8(ps.readAllStandardOutput()).trimmed();
        if (!alias.isEmpty())
            return alias;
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

#if defined(Q_OS_MACOS)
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
#endif // Q_OS_MACOS

void TunManager::applyInterfaceDns()
{
#if defined(Q_OS_MACOS)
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
    m_interfaceDnsApplied = true;
    if (runSudoScutil(script))
        emit logLine(tr("Tunnel interface DNS set (172.28.0.2)."));
    else
        emit logLine(tr("Could not set tunnel interface DNS; DNS may leak."));
#elif defined(Q_OS_LINUX)
    // Same idea via systemd-resolved: point the tunnel interface's DNS at
    // the pre-core's hijack address and route all queries (~.) there, so
    // scoped queries to the LAN resolver cannot leak around the tunnel.
    if (!QFileInfo::exists(QStringLiteral("/usr/bin/resolvectl"))) {
        emit logLine(tr("resolvectl not found; tunnel interface DNS not set, DNS may leak."));
        return;
    }
    m_interfaceDnsApplied = true;
    const QString program = QFileInfo::exists(QStringLiteral("/usr/bin/pkexec"))
                                ? QStringLiteral("/usr/bin/pkexec")
                                : QStringLiteral("/usr/bin/sudo");
    QProcess proc;
    proc.start(program,
               {QStringLiteral("sh"), QStringLiteral("-c"),
                QStringLiteral("resolvectl dns utun100 172.28.0.2 && resolvectl domain utun100 '~.'")});
    const bool ok = proc.waitForStarted(3000) && proc.waitForFinished(120000) && proc.exitCode() == 0;
    if (ok)
        emit logLine(tr("Tunnel interface DNS set (172.28.0.2)."));
    else
        emit logLine(tr("Could not set tunnel interface DNS; DNS may leak."));
#elif defined(Q_OS_WIN)
    // Point the wintun adapter's DNS at the pre-core hijack address so the
    // Windows resolver sends its queries into the tunnel.
    m_interfaceDnsApplied = true;
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = L"netsh.exe";
    const QString params = QStringLiteral("interface ip set dnsservers name=\"utun100\" static 172.28.0.2 primary");
    sei.lpParameters = reinterpret_cast<LPCWSTR>(params.utf16());
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei)) {
        emit logLine(tr("Could not set tunnel interface DNS; DNS may leak."));
        return;
    }
    HANDLE h = sei.hProcess;
    for (int i = 0; i < 300 && WaitForSingleObject(h, 100) != WAIT_OBJECT_0; ++i)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    DWORD code = 1;
    GetExitCodeProcess(h, &code);
    CloseHandle(h);
    if (code == 0)
        emit logLine(tr("Tunnel interface DNS set (172.28.0.2)."));
    else
        emit logLine(tr("Could not set tunnel interface DNS; DNS may leak."));
#endif
}

void TunManager::removeInterfaceDns()
{
#if defined(Q_OS_MACOS)
    const QString script = QStringLiteral("remove State:/Network/Interface/utun100/DNS\nquit\n");
    runSudoScutil(script);
    m_interfaceDnsApplied = false;
#elif defined(Q_OS_LINUX)
    if (!m_interfaceDnsApplied || !QFileInfo::exists(QStringLiteral("/usr/bin/resolvectl")))
        return;
    m_interfaceDnsApplied = false;
    const QString program = QFileInfo::exists(QStringLiteral("/usr/bin/pkexec"))
                                ? QStringLiteral("/usr/bin/pkexec")
                                : QStringLiteral("/usr/bin/sudo");
    QProcess proc;
    proc.start(program, {QStringLiteral("resolvectl"), QStringLiteral("revert"),
                         QStringLiteral("utun100")});
    if (proc.waitForStarted(3000))
        proc.waitForFinished(120000);
#elif defined(Q_OS_WIN)
    if (!m_interfaceDnsApplied)
        return;
    m_interfaceDnsApplied = false;
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = L"netsh.exe";
    const QString params = QStringLiteral("interface ip set dnsservers name=\"utun100\" dhcp");
    sei.lpParameters = reinterpret_cast<LPCWSTR>(params.utf16());
    sei.nShow = SW_HIDE;
    if (ShellExecuteExW(&sei)) {
        HANDLE h = sei.hProcess;
        for (int i = 0; i < 300 && WaitForSingleObject(h, 100) != WAIT_OBJECT_0; ++i)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        CloseHandle(h);
    }
#endif
}

void TunManager::restoreLegacyDns(bool allowElevatedFallback)
{
#if defined(Q_OS_MACOS)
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
#else
    // Legacy Wi-Fi DNS backup only ever existed on macOS (pre-0.3.31);
    // Linux/Windows DNS is per-interface and reverted in removeInterfaceDns.
    Q_UNUSED(allowElevatedFallback);
#endif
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
#if defined(Q_OS_MACOS)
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
#elif defined(Q_OS_LINUX)
    {
        QProcess ip;
        ip.start(QStringLiteral("/usr/bin/ip"), {QStringLiteral("-4"), QStringLiteral("route"),
                                                 QStringLiteral("show"), QStringLiteral("default")});
        if (ip.waitForFinished(3000)) {
            static const QRegularExpression re(QStringLiteral("\\bdev\\s+(\\S+)"));
            const auto m = re.match(QString::fromUtf8(ip.readAllStandardOutput()));
            if (m.hasMatch()) {
                const QString iface = m.captured(1);
                if ((iface.startsWith(QStringLiteral("tun")) || iface.startsWith(QStringLiteral("utun")))
                    && iface != QStringLiteral("utun100")) {
                    emit logLine(tr("Another TUN/VPN is active (%1); turn it off first.").arg(iface));
                    emit errorOccurred(tr("Another TUN/VPN (%1) is active and conflicts with this tunnel; turn it off first.").arg(iface));
                    return false;
                }
            }
        }
    }
#endif
    if (m_engine == QStringLiteral("tun2proxy")) {
        const QString bin2 = m_proc->findBinary(QStringLiteral("tun2proxy"));
        if (bin2.isEmpty()) {
            emit logLine(tr("tun2proxy binary not found for TUN."));
            emit errorOccurred(tr("The tun2proxy binary is missing from the app Resources folder; place it there and rebuild."));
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
    // One-time setup (first TUN use only): installs the root-owned sing-box
    // copy + NOPASSWD sudoers rule so later TUN start/stop never prompt.
    // On failure we simply fall back to the per-launch elevated path.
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

