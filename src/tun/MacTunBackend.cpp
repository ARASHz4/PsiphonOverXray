#include "MacTunBackend.h"
#if defined(Q_OS_MACOS)

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QRegularExpression>
#include <QThread>
#include <QTimer>
#include <cerrno>
#include <csignal>
#include <pwd.h>
#include <unistd.h>

namespace {
const QRegularExpression kDefaultIfaceRe(QStringLiteral("interface:\\s*(\\S+)"));
QString shellQuote(const QString &path)
{
    QString p = path;
    p.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QStringLiteral("'%1'").arg(p);
}

bool pidAlive(qint64 pid)
{
    if (pid <= 0)
        return false;
    if (::kill(static_cast<pid_t>(pid), 0) == 0)
        return true;
    return errno == EPERM; // exists but owned by root
}

// Wait without freezing the GUI: chunked waits pump events so the window
// stays responsive (repaints, log updates) while the admin prompt is up.
bool waitWithEvents(QProcess &proc, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        if (proc.waitForFinished(100))
            return true;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    }
    return proc.state() == QProcess::NotRunning;
}

void sleepWithEvents(int ms)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QThread::msleep(10);
    }
}

bool runElevatedCapture(const QString &shellCmd, QString &out, QString &error)
{
    QString escaped = shellCmd;
    escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    escaped.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    const QString script =
        QStringLiteral("do shell script \"%1\" with administrator privileges").arg(escaped);
    QProcess proc;
    proc.start(QStringLiteral("/usr/bin/osascript"), {QStringLiteral("-e"), script});
    if (!proc.waitForStarted(3000) || !waitWithEvents(proc, 120000)) {
        error = QStringLiteral("Timed out waiting for administrator approval.");
        proc.kill();
        return false;
    }
    out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    if (proc.exitCode() != 0) {
        error = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        if (error.isEmpty())
            error = QStringLiteral("Elevated command failed (exit %1).").arg(proc.exitCode());
        return false;
    }
    return true;
}

const char *kTunInstalledDir = "/usr/local/lib/psiphonoverxray";

QString installedPathFor(const QString &bundledBinary)
{
    return QString::fromLatin1(kTunInstalledDir) + QLatin1Char('/') + QFileInfo(bundledBinary).fileName();
}

QString versionFileFor(const QString &bundledBinary)
{
    return QString::fromLatin1(kTunInstalledDir) + QStringLiteral("/VERSION-") + QFileInfo(bundledBinary).fileName();
}

QStringList versionArgsFor(const QString &binaryPath)
{
    return binaryPath.contains(QStringLiteral("tun2proxy"))
               ? QStringList{QStringLiteral("--version")}
               : QStringList{QStringLiteral("version")};
}

// Per-session caches for the helper readiness probes. A TUN start used to
// run bundledVersionOf + sudo probes (each a spawned process waited on
// synchronously) twice — once in ensureTunSudoers and again in startTun —
// and country switches in tun2proxy/xray mode restarted the pre-core and
// paid it again. The bundled binary cannot change mid-session, and a
// cached "ready" is still re-validated cheaply on every call (installed
// file exists + VERSION stamp still matches) before being trusted.
// Only positive results are cached, so a failed probe is retried next
// time. Invalidated on helper rebuild and on removeInstalledHelper.
QHash<QString, QString> g_bundledVersionCache;
QHash<QString, bool> g_sudoReadyCache;

void invalidateSudoReadyCache(const QString &path = QString())
{
    if (path.isEmpty())
        g_sudoReadyCache.clear();
    else
        g_sudoReadyCache.remove(path);
}

QString bundledVersionOf(const QString &binaryPath)
{
    const auto cached = g_bundledVersionCache.constFind(binaryPath);
    if (cached != g_bundledVersionCache.constEnd())
        return cached.value();
    QProcess proc;
    proc.start(binaryPath, versionArgsFor(binaryPath));
    if (!proc.waitForStarted(3000) || !waitWithEvents(proc, 5000))
        return QString();
    const QStringList lines = QString::fromUtf8(proc.readAllStandardOutput()).split(QLatin1Char('\n'));
    const QString version = lines.isEmpty() ? QString() : lines.first().trimmed();
    if (!version.isEmpty())
        g_bundledVersionCache.insert(binaryPath, version);
    return version;
}

bool sudoProbeOk(const QStringList &args)
{
    QProcess probe;
    QStringList full{QStringLiteral("-n")};
    full += args;
    probe.start(QStringLiteral("/usr/bin/sudo"), full);
    return probe.waitForStarted(3000) && waitWithEvents(probe, 5000) && probe.exitCode() == 0;
}

bool tunSudoReadyFor(const QString &bundledBinary)
{
    const QString installed = installedPathFor(bundledBinary);
    QFileInfo info(installed);
    if (!info.isExecutable())
        return false;
    // Backward compat: pre-0.3.31 installs used a single VERSION file.
    QString versionPath = versionFileFor(bundledBinary);
    if (!QFile::exists(versionPath) && info.fileName() == QStringLiteral("sing-box"))
        versionPath = QString::fromLatin1(kTunInstalledDir) + QStringLiteral("/VERSION");
    QFile versionFile(versionPath);
    if (!versionFile.open(QIODevice::ReadOnly))
        return false;
    const QString installedVersion = QString::fromUtf8(versionFile.readAll()).trimmed();
    // The stamp carries a suffix revision so older installs (whose sudoers
    // lacks the quit-time rm rules for the helper copy and the sudoers file
    // itself) mismatch once and get rebuilt.
    if (installedVersion.isEmpty()
        || installedVersion != bundledVersionOf(bundledBinary) + QStringLiteral("-rm7"))
        return false;
    // The cheap checks above (installed copy + stamp) already passed on
    // this call; a cached positive from earlier this session means the
    // sudo probes below also passed then — skip re-spawning them.
    if (g_sudoReadyCache.value(bundledBinary, false))
        return true;
    // Probe the exact sudo entry this binary will use.
    if (bundledBinary.contains(QStringLiteral("tun2proxy"))) {
        if (!sudoProbeOk({installed, QStringLiteral("--version")}))
            return false;
    } else if (bundledBinary.contains(QStringLiteral("xray"))) {
        if (!sudoProbeOk({installed, QStringLiteral("version")}))
            return false;
    } else if (!sudoProbeOk({installed, QStringLiteral("run"), QStringLiteral("--help")})) {
        return false;
    }
    // Also requires password-less scutil (per-interface TUN DNS); older
    // installs lack it and must be refreshed once.
    QProcess probe;
    probe.start(QStringLiteral("/usr/bin/sudo"), {QStringLiteral("-n"), QStringLiteral("/usr/sbin/scutil")});
    if (!probe.waitForStarted(3000))
        return false;
    probe.write("quit\n");
    probe.closeWriteChannel();
    if (!waitWithEvents(probe, 5000) || probe.exitCode() != 0)
        return false;
    g_sudoReadyCache.insert(bundledBinary, true);
    return true;
}

qint64 childPidOf(qint64 parentPid)
{
    QProcess proc;
    proc.start(QStringLiteral("/usr/bin/pgrep"), {QStringLiteral("-P"), QString::number(parentPid)});
    if (!proc.waitForStarted(3000) || !waitWithEvents(proc, 3000))
        return -1;
    bool okNum = false;
    const qint64 pid = QString::fromUtf8(proc.readAllStandardOutput()).split(QLatin1Char('\n')).first().trimmed().toLongLong(&okNum);
    return okNum ? pid : -1;
}

// The TUN interface name must be free before launch: tun2proxy refuses an
// occupied utun name, and sing-box exit/teardown after an engine switch
// can lag behind our immediate restart. Wait (event-pumping) up to ~5s.
void waitTunIfaceFree(const QString &name)
{
    for (int i = 0; i < 20; ++i) {
        QProcess proc;
        proc.start(QStringLiteral("/sbin/ifconfig"), {name});
        const bool exists = proc.waitForStarted(2000) && waitWithEvents(proc, 2000)
                            && proc.exitCode() == 0;
        if (!exists)
            return;
        sleepWithEvents(250);
    }
}
} // namespace

bool MacTunBackend::startTun(const QString &binaryPath, const QString &configPath,
                               const QString &logPath, QString &error, bool allowElevatedFallback)
{
    if (tunRunning())
        return true;
    clearTun();
    waitTunIfaceFree(QStringLiteral("utun100"));

    // Password-less path: root-owned sing-box copy + narrow sudoers rule
    // (see ensureTunSudoers). Owned by QProcess via sudo, so start/stop
    // never prompt again. Falls through to the osascript daemonizer when
    // the helper is not installed.
    if (tunSudoReadyFor(binaryPath)) {
        m_state->proc->setProperty("tunLogPath", logPath);
        m_state->proc->start(QStringLiteral("/usr/bin/sudo"),
                         {QStringLiteral("-n"), installedPathFor(binaryPath),
                          QStringLiteral("run"), QStringLiteral("-c"), configPath});
        if (!m_state->proc->waitForStarted(3000)) {
            error = QStringLiteral("Failed to launch TUN core via sudo.");
            return false;
        }
        m_state->pid = m_state->proc->processId();
        for (int i = 0; i < 20 && m_state->childPid <= 0; ++i) {
            m_state->childPid = childPidOf(m_state->pid);
            if (m_state->childPid <= 0 && m_state->proc->state() != QProcess::Running)
                break;
            if (m_state->childPid <= 0)
                sleepWithEvents(100);
        }
        if (m_state->proc->state() != QProcess::Running) {
            clearTun();
            error = QStringLiteral("TUN core (sudo) exited immediately — see the Log page.");
            return false;
        }
        m_state->timer->start(1000);
        emitStateChanged();
        return true;
    }

    if (!allowElevatedFallback) {
        // The helper rebuild already consumed this attempt's one password
        // prompt and still is not ready; prompting again via the daemonizer
        // would ask twice for a single TUN enable. Abort instead.
        error = QStringLiteral("TUN helper is not ready after rebuild; retry TUN to rebuild it again.");
        return false;
    }

    // Daemonize with a double-fork + setsid via python3. Plain `nohup ... &`
    // does NOT survive here: under osascript's shell macOS nohup fails with
    // "can't detach from console" and the core dies with the shell, so no
    // utun is ever created. The daemon writes its own pid to a pidfile.
    const QString dir = QFileInfo(logPath).absolutePath();
    const QString scriptPath = dir + QStringLiteral("/tun-daemonize.py");
    const QString pidFilePath = dir + QStringLiteral("/tun-core.pid");
    m_state->corePidPath = pidFilePath;
    QFile::remove(pidFilePath);
    {
        QFile script(scriptPath);
        if (!script.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            error = QStringLiteral("Cannot write TUN daemonizer script.");
            return false;
        }
        script.write(
            "import os, sys\n"
            "binary, log, pidfile = sys.argv[1:4]\n"
            "args = sys.argv[4:]\n"
            "if os.fork() > 0:\n"
            "    sys.exit(0)\n"
            "os.setsid()\n"
            "if os.fork() > 0:\n"
            "    sys.exit(0)\n"
            "logf = open(log, 'ab')\n"
            "os.dup2(logf.fileno(), 1)\n"
            "os.dup2(logf.fileno(), 2)\n"
            "devnull = os.open(os.devnull, os.O_RDONLY)\n"
            "os.dup2(devnull, 0)\n"
            "with open(pidfile, 'w') as f:\n"
            "    f.write(str(os.getpid()))\n"
            "os.execv(binary, [binary] + args)\n");
    }
    const QString shell = QStringLiteral("/usr/bin/python3 %1 %2 %3 %4 'run' '-c' %5")
                              .arg(shellQuote(scriptPath), shellQuote(binaryPath), shellQuote(logPath),
                                   shellQuote(pidFilePath), shellQuote(configPath));
    QString out;
    if (!runElevatedCapture(shell, out, error))
        return false;
    qint64 pid = -1;
    for (int i = 0; i < 60 && pid <= 0; ++i) {
        QFile pidFile(pidFilePath);
        if (pidFile.open(QIODevice::ReadOnly)) {
            bool okNum = false;
            pid = QString::fromUtf8(pidFile.readAll()).trimmed().toLongLong(&okNum);
            if (!okNum)
                pid = -1;
        }
        if (pid <= 0)
            sleepWithEvents(50);
    }
    if (pid <= 0) {
        error = QStringLiteral("TUN daemon did not report a pid — see tun-core.log.");
        return false;
    }
    m_state->pid = pid;
    for (int i = 0; i < 8 && !pidAlive(pid); ++i)
        sleepWithEvents(250);
    if (!pidAlive(pid)) {
        clearTun();
        error = QStringLiteral("TUN core exited immediately — see tun-core.log.");
        return false;
    }
    m_state->timer->start(1000);
    emitStateChanged();
    return true;
}
bool MacTunBackend::startTun2Proxy(const QString &binaryPath, int socksPort, const QString &logPath, QString &error,
                                   bool allowElevatedFallback)
{
    if (tunRunning())
        return true;
    clearTun();
    waitTunIfaceFree(QStringLiteral("utun100"));
    // Launched WITHOUT --setup on purpose: --setup rewrites the Wi-Fi
    // service DNS and /etc/resolv.conf. The app installs the default
    // route itself (setupTunRoutes below) and restores it on stop, so
    // system DNS is never touched in tun2proxy mode.
    const QStringList tunArgs{QStringLiteral("--tun"), QStringLiteral("utun100"),
                              QStringLiteral("--proxy"), QStringLiteral("socks5://127.0.0.1:%1").arg(socksPort),
                              QStringLiteral("--dns"), QStringLiteral("virtual"),
                              QStringLiteral("--dns-addr"), QStringLiteral("1.1.1.1"),
                              // warn, not info: at default verbosity tun2proxy logs
                              // every session; its stdout is a QProcess pipe here
                              // and the flood stalls the UI thread / pipe reads.
                              QStringLiteral("--verbosity"), QStringLiteral("warn")};
    if (tunSudoReadyFor(binaryPath)) {
        m_state->proc->setProperty("tunLogPath", logPath);
        QStringList args{QStringLiteral("-n"), installedPathFor(binaryPath)};
        args += tunArgs;
        m_state->proc->start(QStringLiteral("/usr/bin/sudo"), args);
        if (!m_state->proc->waitForStarted(3000)) {
            error = QStringLiteral("Failed to launch tun2proxy via sudo.");
            return false;
        }
        m_state->pid = m_state->proc->processId();
        for (int i = 0; i < 20 && m_state->childPid <= 0; ++i) {
            m_state->childPid = childPidOf(m_state->pid);
            if (m_state->childPid <= 0 && m_state->proc->state() != QProcess::Running)
                break;
            if (m_state->childPid <= 0)
                sleepWithEvents(100);
        }
        if (m_state->proc->state() != QProcess::Running) {
            clearTun();
            error = QStringLiteral("tun2proxy (sudo) exited immediately — see the Log page.");
            return false;
        }
        if (!setupTunRoutes(error)) {
            m_state->proc->terminate();
            waitWithEvents(*m_state->proc, 3000);
            clearTun();
            return false;
        }
        m_state->timer->start(1000);
        emitStateChanged();
        return true;
    }
    if (!allowElevatedFallback) {
        error = QStringLiteral("TUN helper is not ready after rebuild; retry TUN to rebuild it again.");
        return false;
    }
    // Fallback: double-fork daemonize via osascript (prompts each time).
    const QString dir = QFileInfo(logPath).absolutePath();
    const QString scriptPath = dir + QStringLiteral("/tun-daemonize.py");
    const QString pidFilePath = dir + QStringLiteral("/tun-core.pid");
    m_state->corePidPath = pidFilePath;
    QFile::remove(pidFilePath);
    {
        QFile script(scriptPath);
        if (!script.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            error = QStringLiteral("Cannot write TUN daemonizer script.");
            return false;
        }
        script.write(
            "import os, sys\n"
            "binary, log, pidfile = sys.argv[1:4]\n"
            "args = sys.argv[4:]\n"
            "if os.fork() > 0:\n"
            "    sys.exit(0)\n"
            "os.setsid()\n"
            "if os.fork() > 0:\n"
            "    sys.exit(0)\n"
            "logf = open(log, 'ab')\n"
            "os.dup2(logf.fileno(), 1)\n"
            "os.dup2(logf.fileno(), 2)\n"
            "devnull = os.open(os.devnull, os.O_RDONLY)\n"
            "os.dup2(devnull, 0)\n"
            "with open(pidfile, 'w') as f:\n"
            "    f.write(str(os.getpid()))\n"
            "os.execv(binary, [binary] + args)\n");
    }
    QStringList quotedArgs;
    for (const QString &a : tunArgs)
        quotedArgs.append(shellQuote(a));
    const QString shell = QStringLiteral("/usr/bin/python3 %1 %2 %3 %4 %5")
                              .arg(shellQuote(scriptPath), shellQuote(binaryPath), shellQuote(logPath),
                                   shellQuote(pidFilePath), quotedArgs.join(QLatin1Char(' ')));
    QString out;
    if (!runElevatedCapture(shell, out, error))
        return false;
    qint64 pid = -1;
    for (int i = 0; i < 60 && pid <= 0; ++i) {
        QFile pidFile(pidFilePath);
        if (pidFile.open(QIODevice::ReadOnly)) {
            bool okNum = false;
            pid = QString::fromUtf8(pidFile.readAll()).trimmed().toLongLong(&okNum);
            if (!okNum)
                pid = -1;
        }
        if (pid <= 0)
            sleepWithEvents(50);
    }
    if (pid <= 0) {
        error = QStringLiteral("tun2proxy daemon did not report a pid — see tun-core.log.");
        return false;
    }
    m_state->pid = pid;
    for (int i = 0; i < 8 && !pidAlive(pid); ++i)
        sleepWithEvents(250);
    if (!pidAlive(pid)) {
        clearTun();
        error = QStringLiteral("tun2proxy exited immediately — see tun-core.log.");
        return false;
    }
    if (!setupTunRoutes(error)) {
        QString out, killError;
        runElevatedCapture(QStringLiteral("kill %1").arg(pid), out, killError);
        clearTun();
        return false;
    }
    m_state->timer->start(1000);
    emitStateChanged();
    return true;
}
void MacTunBackend::stopTun()
{
    // Owned sudo process: terminating it makes sudo forward the signal to
    // the sing-box child — no password prompt.
    if (m_state->proc && m_state->proc->state() != QProcess::NotRunning) {
        m_state->proc->terminate();
        if (!waitWithEvents(*m_state->proc, 3000)) {
            m_state->proc->kill();
            waitWithEvents(*m_state->proc, 2000);
        }
        removeTunRoutes();
        restoreSystemDnsSnapshot();
        clearTun();
        emitStateChanged();
        return;
    }
    const qint64 pid = (m_state->childPid > 0 ? m_state->childPid : m_state->pid);
    if (pid <= 0) {
        removeTunRoutes();
        restoreSystemDnsSnapshot();
        return;
    }
    // Password-less kill when the sudoers helper is installed.
    {
        QProcess proc;
        proc.start(QStringLiteral("/usr/bin/sudo"),
                   {QStringLiteral("-n"), QStringLiteral("/bin/kill"), QString::number(pid)});
        const bool started = proc.waitForStarted(3000);
        const bool ok = started && waitWithEvents(proc, 10000) && proc.exitCode() == 0;
        if (ok) {
            for (int i = 0; i < 8 && pidAlive(pid); ++i)
                sleepWithEvents(250);
            removeTunRoutes();
        restoreSystemDnsSnapshot();
            clearTun();
            emitStateChanged();
            return;
        }
    }
    // Fallback: elevated kill via osascript (prompts).
    QString out, error;
    runElevatedCapture(QStringLiteral("kill %1").arg(pid), out, error);
    for (int i = 0; i < 8 && pidAlive(pid); ++i)
        sleepWithEvents(250);
    if (pidAlive(pid)) {
        runElevatedCapture(QStringLiteral("kill -9 %1").arg(pid), out, error);
        sleepWithEvents(300);
    }
    removeTunRoutes();
        restoreSystemDnsSnapshot();
    clearTun();
    emitStateChanged();
}
bool MacTunBackend::tunRunning() const
{
    if (m_state->proc && m_state->proc->state() == QProcess::Running)
        return true;
    if (m_state->pid <= 0)
        return false;
    if (::kill(static_cast<pid_t>(m_state->pid), 0) == 0)
        return true;
    return errno == EPERM;
    return false;
}
void MacTunBackend::checkAlive()
{
    if (m_state->proc && m_state->proc->state() == QProcess::Running) {
        if (m_state->childPid <= 0)
            m_state->childPid = childPidOf(m_state->pid);
        return;
    }
    if (m_state->proc && m_state->proc->state() != QProcess::NotRunning)
        return; // still starting
    if (m_state->pid > 0 && !pidAlive(m_state->pid)) {
        clearTun();
        emitStateChanged();
    }
}
void MacTunBackend::adoptTunPid(qint64 pid)
{
    if (pid <= 0)
        return;
    m_state->pid = pid;
    if (pidAlive(pid))
        m_state->timer->start(1000);
    else
        clearTun();
}
bool MacTunBackend::ensureTunSudoers(const QString &bundledBinary, QString &error, bool *installAttempted)
{
    // Pre-start check: tunSudoReadyFor compares the installed VERSION stamp
    // with the bundled binary version and probes the exact sudo entries.
    // Any mismatch (first use, binary update, legacy install) falls through
    // to ONE elevated rebuild below; later uses never prompt.
    if (tunSudoReadyFor(bundledBinary))
        return true;
    QString user = QString::fromLocal8Bit(qgetenv("USER")).trimmed();
    if (user.isEmpty()) {
        if (const struct passwd *pw = getpwuid(getuid()))
            user = QString::fromLocal8Bit(pw->pw_name).trimmed();
    }
    const QString version = bundledVersionOf(bundledBinary);
    if (user.isEmpty() || version.isEmpty()) {
        error = QStringLiteral("Cannot determine user or TUN binary version for helper setup.");
        return false;
    }
    const QString installed = installedPathFor(bundledBinary);
    const QString dir = QString::fromLatin1(kTunInstalledDir);
    // Single line (no embedded newline: AppleScript strings cannot span lines).
    // Both tunnel binaries are always allowed so either engine can be
    // installed first; networksetup stays for legacy DNS restore.
    // Run commands are pinned to the exact argument shapes the app uses:
    // sing-box/xray only with the app-generated TUN configs (fixed file
    // names; the support-dir prefix varies per user and contains spaces, so
    // it stays a leading wildcard), tun2proxy only with its fixed flag list
    // for the two possible proxy ports. The probe commands above
    // (run --help / --version / version) are exact entries of their own.
    // route/kill/networksetup/scutil keep their broader patterns on purpose:
    // their argument sequences are built dynamically (route sequences, pids,
    // DNS server lists) and narrowing them risks breaking the password-less
    // flow. The rm rules have NO wildcards and exact argument lists: they
    // only ever delete the helper copy + stamps, then this sudoers file
    // itself, on clean quit (removeInstalledHelper).
    const QString sudoers =
        QStringLiteral("%1 ALL=(root) NOPASSWD: %2/sing-box run -c *tun-pre-config.json, %2/sing-box run --help, "
                       "%2/xray run -c *tun-xray-pre-config.json, %2/xray version, "
                       "%2/tun2proxy --version, "
                       "%2/tun2proxy --tun utun100 --proxy socks5://127.0.0.1:18080 --dns virtual --dns-addr 1.1.1.1 --verbosity warn, "
                       "%2/tun2proxy --tun utun100 --proxy socks5://127.0.0.1:1081 --dns virtual --dns-addr 1.1.1.1 --verbosity warn, "
                       "/bin/kill *, /bin/kill -HUP *, /sbin/pfctl -F states, "
                       "/sbin/route *, "
                       "/usr/sbin/scutil, "
                       "/usr/sbin/networksetup -setdnsservers *, "
                       "/usr/sbin/networksetup -getdnsservers *, "
                       "/bin/rm -f %2/sing-box %2/tun2proxy %2/xray %2/VERSION-sing-box %2/VERSION-tun2proxy %2/VERSION-xray %2/VERSION, "
                       "/bin/rm -f /etc/sudoers.d/psiphonoverxray")
            .arg(user, dir);
    const QString tmp = QStringLiteral("/tmp/psiphonoverxray.sudoers.tmp");
    // NOTE: %s must stay a bare %s (no %%): QString::arg only replaces
    // %1..%99, so %%s reaches printf literally and writes "%s" into the
    // files (which broke the version check and the sudoers content).
    // Core helper first (binary + VERSION stamp + sudoers); the pam_tid step
    // (Touch ID for sudo system-wide) runs last and best-effort: its failure
    // must never abort the install, or no helper file is ever written and
    // every TUN start re-prompts.
    const QString shell =
        QStringLiteral("install -d -m 0755 %1 && cp %2 %3 && chown root:wheel %3 && chmod 0755 %3 && "
                       "printf '%s' %4 > %5 && printf '%s\\n' %6 > %7 && visudo -c -f %7 >/dev/null && "
                       "install -m 0440 %7 /etc/sudoers.d/psiphonoverxray && rm -f %7; "
                       "(grep -q pam_tid /etc/pam.d/sudo_local 2>/dev/null || printf '%s\\n' 'auth sufficient pam_tid.so' >> /etc/pam.d/sudo_local 2>/dev/null) || true")
            .arg(shellQuote(dir), shellQuote(bundledBinary), shellQuote(installed),
                 shellQuote(version + QStringLiteral("-rm7")), shellQuote(versionFileFor(bundledBinary)),
                 shellQuote(sudoers), shellQuote(tmp));
    QString out;
    if (installAttempted)
        *installAttempted = true;
    if (!runElevatedCapture(shell, out, error))
        return false;
    // The helper copy/stamp/sudoers were just rewritten: drop any cached
    // probe result for this binary so the verification below probes once
    // and re-caches the fresh state.
    invalidateSudoReadyCache(bundledBinary);
    if (!tunSudoReadyFor(bundledBinary)) {
        error = QStringLiteral("TUN helper setup finished but verification failed.");
        return false;
    }
    emitOutput(QStringLiteral("Password-less TUN helper installed (one-time setup)."));
    return true;
}
void MacTunBackend::removeInstalledHelper()
{
    const QString dir = QString::fromLatin1(kTunInstalledDir);
    const QStringList files{
        dir + QStringLiteral("/sing-box"),
        dir + QStringLiteral("/tun2proxy"),
        dir + QStringLiteral("/xray"),
        dir + QStringLiteral("/VERSION-sing-box"),
        dir + QStringLiteral("/VERSION-tun2proxy"),
        dir + QStringLiteral("/VERSION-xray"),
        dir + QStringLiteral("/VERSION"), // legacy pre-0.3.31 stamp
    };
    bool anyPresent = false;
    for (const QString &f : files)
        anyPresent = anyPresent || QFile::exists(f);
    // The sudoers file itself is removed last (see below), so even a quit
    // that died between the two removals leaves only the inert rule behind,
    // never a still-usable helper copy without its rule.
    const QString sudoersFile = QStringLiteral("/etc/sudoers.d/psiphonoverxray");
    const bool sudoersPresent = QFile::exists(sudoersFile);
    // The removal below deletes the helper copy and sudoers rule (quit-time
    // cleanup, unchanged): invalidate cached probe results so a later call
    // in this process can never trust a stale "ready".
    invalidateSudoReadyCache();
    if (!anyPresent && !sudoersPresent)
        return;
    if (anyPresent) {
        // Exact argv (order matters): matches the wildcard-free sudoers
        // rm rule for the helper files. Legacy installs without that rule
        // simply fail here and the copy is refreshed (and later removed)
        // after the next helper rebuild.
        QProcess proc;
        QStringList args{QStringLiteral("-n"), QStringLiteral("/bin/rm"), QStringLiteral("-f")};
        args += files;
        proc.start(QStringLiteral("/usr/bin/sudo"), args);
        if (proc.waitForStarted(3000) && proc.waitForFinished(5000) && proc.exitCode() == 0) {
            emitOutput(QStringLiteral("Removed TUN helper copy on exit (recreated on next TUN start)."));
        } else {
            emitOutput(QStringLiteral("Could not remove TUN helper copy on exit; it will be refreshed on next TUN start."));
        }
    }
    if (sudoersPresent) {
        // Exact argv, matches the rm rule for the sudoers file itself. Must
        // run last: once the file is gone no password-less sudo works until
        // the next helper setup. Installs predating this rule (-rm6) fail
        // the authorization here; their file is overwritten on next setup.
        QProcess proc;
        proc.start(QStringLiteral("/usr/bin/sudo"),
                   {QStringLiteral("-n"), QStringLiteral("/bin/rm"), QStringLiteral("-f"), sudoersFile});
        if (proc.waitForStarted(3000) && proc.waitForFinished(5000) && proc.exitCode() == 0) {
            emitOutput(QStringLiteral("Removed TUN sudoers rule on exit (recreated on next TUN start)."));
        } else {
            emitOutput(QStringLiteral("Could not remove TUN sudoers rule on exit; it will be overwritten on next TUN start."));
        }
    }
}
QString MacTunBackend::defaultInterfaceName() const
{
    // Prefer the Wi-Fi device (e.g. en0): binding the engine outbound to the
    // physical interface keeps its own traffic out of the TUN utun (loop
    // protection, same anti-loop idea).
    QProcess proc;
    proc.start(QStringLiteral("/usr/sbin/networksetup"), {QStringLiteral("-listallhardwareports")});
    if (waitWithEvents(proc, 3000)) {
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
    if (waitWithEvents(route, 3000)) {
        const auto &re = kDefaultIfaceRe;
        const auto m = re.match(QString::fromUtf8(route.readAllStandardOutput()));
        if (m.hasMatch())
            return m.captured(1);
    }
    return QString();
}
QString MacTunBackend::tunDnsServiceName() const
{
    QProcess proc;
    proc.start(QStringLiteral("/usr/sbin/networksetup"), {QStringLiteral("-listallnetworkservices")});
    if (waitWithEvents(proc, 3000)) {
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

QString MacTunBackend::tunDnsBackupPath() const
{
    return m_supportDir + QStringLiteral("/tun-dns-backup.txt");
}

QString MacTunBackend::dnsSnapshotPath() const
{
    return m_supportDir + QStringLiteral("/tun-dns-snapshot.txt");
}

static bool runSudoNetworksetupDns(const QStringList &args)
{
    QProcess proc;
    QStringList full{QStringLiteral("-n"), QStringLiteral("/usr/sbin/networksetup")};
    full += args;
    proc.start(QStringLiteral("/usr/bin/sudo"), full);
    return proc.waitForStarted(3000) && waitWithEvents(proc, 5000) && proc.exitCode() == 0;
}

static bool runSudoScutil(const QString &script)
{
    QProcess proc;
    proc.start(QStringLiteral("/usr/bin/sudo"), {QStringLiteral("-n"), QStringLiteral("/usr/sbin/scutil")});
    if (!proc.waitForStarted(3000))
        return false;
    proc.write(script.toUtf8());
    proc.closeWriteChannel();
    return waitWithEvents(proc, 5000) && proc.exitCode() == 0;
}

void MacTunBackend::restoreSystemDnsSnapshot()
{
    QFile f(dnsSnapshotPath());
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QStringList lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    f.close();
    if (lines.isEmpty())
        return;
    QStringList args{QStringLiteral("-setdnsservers"), tunDnsServiceName()};
    if (lines.at(0) == QStringLiteral("auto")) {
        args.append(QStringLiteral("Empty")); // back to DHCP-provided servers
    } else {
        for (int i = 1; i < lines.size(); ++i)
            args.append(lines.at(i).trimmed());
    }
    if (runSudoNetworksetupDns(args)) {
        QFile::remove(dnsSnapshotPath());
        logLineTun(trTun("System DNS restored."));
    } else {
        // Keep the snapshot: startup recovery retries on next launch.
        logLineTun(trTun("Could not restore system DNS."));
    }
}

bool MacTunBackend::runRouteSequence(const QList<QStringList> &commands, int firstRequiredIndex)
{
    // Prefer password-less sudo route (helper sudoers rule); fall back to
    // one elevated shell for the whole sequence (single prompt).
    QProcess probe;
    probe.start(QStringLiteral("/usr/bin/sudo"),
                {QStringLiteral("-n"), QStringLiteral("/sbin/route"), QStringLiteral("-n"),
                 QStringLiteral("get"), QStringLiteral("default")});
    const bool sudoOk = probe.waitForStarted(3000) && waitWithEvents(probe, 5000) && probe.exitCode() == 0;
    if (sudoOk) {
        for (int i = 0; i < commands.size(); ++i) {
            QProcess proc;
            QStringList args{QStringLiteral("-n"), QStringLiteral("/sbin/route")};
            args += commands.at(i);
            proc.start(QStringLiteral("/usr/bin/sudo"), args);
            const bool ok = proc.waitForStarted(3000) && waitWithEvents(proc, 5000) && proc.exitCode() == 0;
            if (!ok && i >= firstRequiredIndex)
                return false;
        }
        return true;
    }
    // Deletes separated by ';', required adds chained by '&&'.
    QString shell;
    for (int i = 0; i < commands.size(); ++i) {
        QStringList tokens{QStringLiteral("route")};
        tokens += commands.at(i);
        QStringList quoted;
        for (const QString &tok : tokens)
            quoted.append(shellQuote(tok));
        if (i > 0)
            shell += (i >= firstRequiredIndex) ? QStringLiteral(" && ") : QStringLiteral("; ");
        shell += quoted.join(QLatin1Char(' '));
        if (i < firstRequiredIndex)
            shell += QStringLiteral(" 2>/dev/null");
    }
    QString out, error;
    return runElevatedCapture(shell, out, error);
}

QString MacTunBackend::tunPeerGateway() const
{
    for (int i = 0; i < 20; ++i) {
        QProcess proc;
        proc.start(QStringLiteral("/sbin/ifconfig"), {QStringLiteral("utun100")});
        if (waitWithEvents(proc, 2000) && proc.exitCode() == 0) {
            static const QRegularExpression peerRe(QStringLiteral("-->\\s*(\\d+\\.\\d+\\.\\d+\\.\\d+)"));
            const auto m = peerRe.match(QString::fromUtf8(proc.readAllStandardOutput()));
            if (m.hasMatch())
                return m.captured(1);
        }
        sleepWithEvents(250);
    }
    return QString();
}

bool MacTunBackend::setupTunRoutes(QString &error)
{
    if (m_routesInstalled)
        return true;
    // Original default gateway/interface (read-only, no sudo needed).
    QString origGw;
    QString origIface;
    {
        QProcess proc;
        proc.start(QStringLiteral("/sbin/route"), {QStringLiteral("-n"), QStringLiteral("get"), QStringLiteral("default")});
        if (waitWithEvents(proc, 5000)) {
            const QString out = QString::fromUtf8(proc.readAllStandardOutput());
            static const QRegularExpression gwRe(QStringLiteral("gateway:\\s*(\\d+\\.\\d+\\.\\d+\\.\\d+)"));
            static const QRegularExpression ifRe(QStringLiteral("interface:\\s*(\\S+)"));
            const auto gm = gwRe.match(out);
            const auto im = ifRe.match(out);
            if (gm.hasMatch())
                origGw = gm.captured(1);
            if (im.hasMatch())
                origIface = im.captured(1);
        }
    }
    if (origGw.isEmpty() || origIface.isEmpty()) {
        error = QStringLiteral("Cannot determine default gateway/interface for TUN routes.");
        return false;
    }
    // Tunnel gateway = peer address of utun100 (assigned by tun2proxy).
    const QString tunGw = tunPeerGateway();
    if (tunGw.isEmpty()) {
        error = QStringLiteral("TUN interface did not come up.");
        return false;
    }
    m_routesOrigGateway = origGw;
    m_routesOrigIface = origIface;
    m_routesInstalled = true;
    const QList<QStringList> seq{
        {QStringLiteral("delete"), QStringLiteral("default")},
        {QStringLiteral("delete"), QStringLiteral("default"), QStringLiteral("-ifscope"), origIface},
        {QStringLiteral("add"), QStringLiteral("default"), tunGw},
        {QStringLiteral("add"), QStringLiteral("default"), origGw, QStringLiteral("-ifscope"), origIface},
    };
    if (!runRouteSequence(seq, 2)) {
        removeTunRoutes();
        error = QStringLiteral("Failed to install TUN routes.");
        return false;
    }
    return true;
}

bool MacTunBackend::setupDefaultRoutes(QString &error)
{
    return setupTunRoutes(error);
}

bool MacTunBackend::removeDefaultRoutes()
{
    return removeTunRoutes();
}

bool MacTunBackend::removeTunRoutes()
{
    if (!m_routesInstalled)
        return true;
    const QList<QStringList> seq{
        {QStringLiteral("delete"), QStringLiteral("default")},
        {QStringLiteral("delete"), QStringLiteral("default"), QStringLiteral("-ifscope"), m_routesOrigIface},
        {QStringLiteral("add"), QStringLiteral("default"), m_routesOrigGateway},
    };
    const bool ok = runRouteSequence(seq, 2);
    if (ok) {
        m_routesInstalled = false;
    } else {
        logLineTun(trTun("Could not restore default route."));
    }
    return ok;
}

void MacTunBackend::flushConnectionStates()
{
    // Reset pre-existing flows so apps abandon direct connections made
    // before the tunnel and reconnect through it (established sockets do
    // not migrate when routes change; browsers would otherwise keep
    // showing the old direct IP until their pooled connections expire).
    QProcess proc;
    proc.start(QStringLiteral("/usr/bin/sudo"),
               {QStringLiteral("-n"), QStringLiteral("/sbin/pfctl"), QStringLiteral("-F"),
                QStringLiteral("states")});
    const bool ok = proc.waitForStarted(3000) && waitWithEvents(proc, 5000) && proc.exitCode() == 0;
    if (!ok)
        logLineTun(trTun("Could not flush existing connections; reopening apps may be needed."));
    // Resolver cache: drop stale (pre-tunnel) answers so fresh queries go
    // through the captured path immediately.
    {
        QProcess flush;
        flush.start(QStringLiteral("/usr/bin/dscacheutil"), {QStringLiteral("-flushcache")});
        if (flush.waitForStarted(3000))
            waitWithEvents(flush, 3000);
    }
    QProcess pg;
    pg.start(QStringLiteral("/usr/bin/pgrep"), {QStringLiteral("mDNSResponder")});
    if (waitWithEvents(pg, 3000)) {
        bool okNum = false;
        const qint64 pid = QString::fromUtf8(pg.readAllStandardOutput()).split(QLatin1Char('\n'))
                               .first().trimmed().toLongLong(&okNum);
        if (okNum && pid > 0) {
            QProcess kill;
            kill.start(QStringLiteral("/usr/bin/sudo"),
                       {QStringLiteral("-n"), QStringLiteral("/bin/kill"), QStringLiteral("-HUP"),
                        QString::number(pid)});
            waitWithEvents(kill, 5000);
        }
    }
}

void MacTunBackend::applyScopedDns()
{
    // Route capture first (host routes for the configured DNS servers),
    // then scoped per-interface DNS pointing at the tunnel DNS address.
    // Scoped DNS is what actually stops link-local IPv6 resolver traffic:
    // fe80:: servers cannot be routed via the tunnel gateway, and without
    // a scoped server the system resolver keeps querying them directly
    // via en0 (the Xray DNS leak). Scoped state lives in the dynamic
    // store keyed to utun100 and is removed on stop (see
    // removeInterfaceDns); the Wi-Fi service DNS is never modified.
    applyInterfaceDns();
    const QString script = QStringLiteral(
        "d.init\n"
        "d.add ServerAddresses * %1\n"
        "set State:/Network/Interface/utun100/DNS\n"
        "quit\n")
                               .arg(m_dnsServer);
    if (runSudoScutil(script))
        logLineTun(trTun("Tunnel interface DNS set (%1).").arg(m_dnsServer));
    else
        logLineTun(trTun("Could not set tunnel interface DNS; DNS may leak."));
}

void MacTunBackend::applyInterfaceDns()
{
    // Route-based DNS capture WITHOUT touching any DNS setting: read the
    // currently configured IPv4 DNS servers (scutil, read-only) and add a
    // host route for each via the tunnel gateway, so resolver traffic
    // enters the tunnel (sing-box hijack / tun2proxy virtual / xray dns
    // outbound answers it) instead of exiting via en0 to the LAN resolver.
    // Neither the Wi-Fi service DNS nor the scoped per-interface DNS
    // (dynamic store) is modified; routes are removed on stop.
    const QString gw = tunPeerGateway();
    if (gw.isEmpty()) {
        logLineTun(trTun("Could not set tunnel interface DNS; DNS may leak."));
        return;
    }
    QStringList ips;
    QStringList ipsV6;
    {
        QProcess proc;
        proc.start(QStringLiteral("/usr/sbin/scutil"), {QStringLiteral("--dns")});
        if (waitWithEvents(proc, 5000)) {
            const QString out = QString::fromUtf8(proc.readAllStandardOutput());
            static const QRegularExpression nsRe(QStringLiteral("nameserver\\[\\d+\\]\\s*:\\s*(\\d+\\.\\d+\\.\\d+\\.\\d+)"));
            auto it = nsRe.globalMatch(out);
            while (it.hasNext()) {
                const QString ip = it.next().captured(1);
                // Skip tunnel-internal addresses if a previous scoped
                // entry is still listed.
                if (ip != gw && ip != QStringLiteral("172.28.0.2") && ip != QStringLiteral("198.18.0.1")
                    && ip != QStringLiteral("10.0.0.1") && !ips.contains(ip))
                    ips.append(ip);
            }
            // IPv6 DNS servers too (leak tests prefer v6): queries to them
            // exit via en0 otherwise. Link-local fe80::/10 servers are
            // included as well (scope suffix stripped by the regex): a
            // host route via the tunnel v6 gateway captures them into the
            // tunnel even though they are normally on-link only.
            static const QRegularExpression ns6Re(QStringLiteral("nameserver\\[\\d+\\]\\s*:\\s*([0-9a-fA-F:]+)"));
            auto it6 = ns6Re.globalMatch(out);
            while (it6.hasNext()) {
                QString ip = it6.next().captured(1);
                const QString lower = ip.toLower();
                if (ip != QStringLiteral("::1") && !lower.startsWith(QStringLiteral("fdfe:dcba:9876:"))
                    && !ipsV6.contains(ip))
                    ipsV6.append(ip);
            }
        }
    }
    // IPv6 capture only where the tunnel has a v6 gateway (sing-box/Xray
    // pre-cores at fdfe:dcba:9876::1; tun2proxy has none without -6).
    const bool hasV6Gw = m_dnsServer == QStringLiteral("172.28.0.2");
    if (ips.isEmpty() && ipsV6.isEmpty()) {
        logLineTun(trTun("Could not set tunnel interface DNS; DNS may leak."));
        return;
    }
    if (!hasV6Gw)
        ipsV6.clear();
    // Install each host route independently: one rejected route (e.g. a
    // link-local IPv6 server the kernel refuses to route via the tunnel
    // gateway) must not abort capture for the remaining servers.
    QStringList installed;
    for (const QString &ip : ips) {
        if (runRouteCommand({QStringLiteral("add"), QStringLiteral("-host"), ip, gw}))
            installed.append(ip);
    }
    QStringList installedV6;
    for (const QString &ip : ipsV6) {
        if (runRouteCommand({QStringLiteral("add"), QStringLiteral("-inet6"), QStringLiteral("-host"), ip,
                             QStringLiteral("fdfe:dcba:9876::1")}))
            installedV6.append(ip);
    }
    if (installed.isEmpty() && installedV6.isEmpty()) {
        logLineTun(trTun("Could not set tunnel interface DNS; DNS may leak."));
        return;
    }
    m_dnsRouteIps = installed;
    m_dnsRouteIpsV6 = installedV6;
    m_dnsRouteGateway = gw;
    m_dnsApplied = true;
    logLineTun(trTun("DNS capture routes installed for %1 server(s).").arg(installed.size() + installedV6.size()));
}

bool MacTunBackend::runRouteCommand(const QStringList &args)
{
    if (m_routeSudoOk < 0) {
        QProcess probe;
        probe.start(QStringLiteral("/usr/bin/sudo"),
                    {QStringLiteral("-n"), QStringLiteral("/sbin/route"), QStringLiteral("-n"),
                     QStringLiteral("get"), QStringLiteral("default")});
        m_routeSudoOk = (probe.waitForStarted(3000) && waitWithEvents(probe, 5000) && probe.exitCode() == 0) ? 1 : 0;
    }
    if (m_routeSudoOk == 1) {
        QProcess proc;
        QStringList full{QStringLiteral("-n"), QStringLiteral("/sbin/route")};
        full += args;
        proc.start(QStringLiteral("/usr/bin/sudo"), full);
        return proc.waitForStarted(3000) && waitWithEvents(proc, 5000) && proc.exitCode() == 0;
    }
    QStringList tokens{QStringLiteral("/sbin/route")};
    tokens += args;
    QStringList quoted;
    for (const QString &tok : tokens)
        quoted.append(shellQuote(tok));
    QString out, error;
    return runElevatedCapture(quoted.join(QLatin1Char(' ')), out, error);
}
void MacTunBackend::removeInterfaceDns()
{
    // Always drop any scoped DNS state for utun100 (set by applyScopedDns
    // for sing-box/Xray, or left by older builds).
    {
        const QString script = QStringLiteral("remove State:/Network/Interface/utun100/DNS\nquit\n");
        runSudoScutil(script);
    }
    if (m_dnsRouteIps.isEmpty() && m_dnsRouteIpsV6.isEmpty()) {
        m_dnsApplied = false;
        return;
    }
    for (const QString &ip : m_dnsRouteIps)
        runRouteCommand({QStringLiteral("delete"), QStringLiteral("-host"), ip});
    for (const QString &ip : m_dnsRouteIpsV6)
        runRouteCommand({QStringLiteral("delete"), QStringLiteral("-inet6"), QStringLiteral("-host"), ip});
    m_dnsRouteIps.clear();
    m_dnsRouteIpsV6.clear();
    m_dnsRouteGateway.clear();
    m_dnsApplied = false;
}
void MacTunBackend::restoreLegacyDns(bool allowElevatedFallback)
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
        logLineTun(trTun("System DNS restored."));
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
    if (proc.waitForStarted(3000) && waitWithEvents(proc, 120000) && proc.exitCode() == 0)
        logLineTun(trTun("System DNS restored."));
    else
        logLineTun(trTun("Failed to restore system DNS."));
    Q_UNUSED(allowElevatedFallback);
}
QString MacTunBackend::foreignTunInterface() const
{
    QProcess route;
    route.start(QStringLiteral("/sbin/route"), {QStringLiteral("-n"), QStringLiteral("get"), QStringLiteral("default")});
    if (waitWithEvents(route, 3000)) {
        const auto &re = kDefaultIfaceRe;
        const auto m = re.match(QString::fromUtf8(route.readAllStandardOutput()));
        if (m.hasMatch()) {
            const QString iface = m.captured(1);
            if (iface.startsWith(QStringLiteral("utun")) && iface != QStringLiteral("utun100"))
                return iface;
        }
    }
    return QString();
}
#endif // Q_OS_MACOS
