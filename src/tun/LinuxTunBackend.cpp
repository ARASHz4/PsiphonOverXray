#include "LinuxTunBackend.h"
#if defined(Q_OS_LINUX)

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QThread>
#include <QTimer>
#include <cerrno>
#include <csignal>
#include <unistd.h>

namespace {
// Linux TUN helpers (pkexec-elevated pre-core, tracked like the macOS
// sudo path: the QProcess owns pkexec, which execs the tunnel binary).
bool pidAlive(qint64 pid)
{
    if (pid <= 0)
        return false;
    if (::kill(static_cast<pid_t>(pid), 0) == 0)
        return true;
    return errno == EPERM; // exists but owned by root
}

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

// The TUN interface name must be free before launch (tun2proxy refuses
// an occupied name; teardown after an engine switch can lag). Wait up
// to ~5s (event-pumping) for it to disappear.
void waitTunIfaceFree(const QString &name)
{
    for (int i = 0; i < 20; ++i) {
        QProcess proc;
        proc.start(QStringLiteral("/usr/bin/ip"), {QStringLiteral("link"), QStringLiteral("show"), name});
        const bool exists = proc.waitForStarted(2000) && proc.waitForFinished(2000)
                            && proc.exitCode() == 0;
        if (!exists)
            return;
        sleepWithEvents(250);
    }
}

// Launches an already-root-target command through pkexec when present
// (graphical prompt on the desktop session), else plain sudo.
QStringList elevatedProgram(const QStringList &targetArgs, QString &program)
{
    if (QFileInfo::exists(QStringLiteral("/usr/bin/pkexec"))) {
        program = QStringLiteral("/usr/bin/pkexec");
        return targetArgs;
    }
    program = QStringLiteral("/usr/bin/sudo");
    return targetArgs;
}

} // namespace

bool LinuxTunBackend::startTun(const QString &binaryPath, const QString &configPath,
                               const QString &logPath, QString &error, bool allowElevatedFallback)
{
    if (tunRunning())
        return true;
    clearTun();
    waitTunIfaceFree(QStringLiteral("utun100"));
    // pkexec (graphical polkit prompt) owns the process; pkexec execs
    // sing-box, so terminate() reaches it and the utun/routes disappear
    // with it. sudo is the fallback when pkexec is absent.
    QString program;
    const QStringList args = elevatedProgram(
        {binaryPath, QStringLiteral("run"), QStringLiteral("-c"), configPath}, program);
    m_state->proc->setProperty("tunLogPath", logPath);
    m_state->proc->start(program, args);
    if (!m_state->proc->waitForStarted(3000)) {
        error = QStringLiteral("Failed to launch TUN core via %1.").arg(program);
        return false;
    }
    m_state->pid = m_state->proc->processId();
    // The elevated prompt may sit open for a while; the pre-core counts as
    // started once it survives the first moments after launch.
    for (int i = 0; i < 1200; ++i) {
        if (m_state->proc->state() != QProcess::Running)
            break;
        if (i >= 20) {
            m_state->timer->start(1000);
            emitStateChanged();
            return true;
        }
        sleepWithEvents(100);
    }
    clearTun();
    error = QStringLiteral("TUN core exited immediately — see the Log page.");
    return false;
}
bool LinuxTunBackend::startTun2Proxy(const QString &binaryPath, int socksPort, const QString &logPath, QString &error,
                                   bool allowElevatedFallback)
{
    if (tunRunning())
        return true;
    clearTun();
    waitTunIfaceFree(QStringLiteral("utun100"));
    // --setup is required with root: without it tun2proxy creates the
    // interface but never installs routes, so nothing enters the tunnel.
    const QStringList tunArgs{QStringLiteral("--setup"),
                              QStringLiteral("--tun"), QStringLiteral("utun100"),
                              QStringLiteral("--proxy"), QStringLiteral("socks5://127.0.0.1:%1").arg(socksPort),
                              QStringLiteral("--dns"), QStringLiteral("virtual"),
                              QStringLiteral("--dns-addr"), QStringLiteral("1.1.1.1"),
                              QStringLiteral("--verbosity"), QStringLiteral("warn")};
    QString program;
    QStringList target{binaryPath};
    target += tunArgs;
    const QStringList args = elevatedProgram(target, program);
    m_state->proc->setProperty("tunLogPath", logPath);
    m_state->proc->start(program, args);
    if (!m_state->proc->waitForStarted(3000)) {
        error = QStringLiteral("Failed to launch tun2proxy via %1.").arg(program);
        return false;
    }
    m_state->pid = m_state->proc->processId();
    for (int i = 0; i < 1200; ++i) {
        if (m_state->proc->state() != QProcess::Running)
            break;
        if (i >= 20) {
            m_state->timer->start(1000);
            emitStateChanged();
            return true;
        }
        sleepWithEvents(100);
    }
    clearTun();
    error = QStringLiteral("tun2proxy exited immediately — see the Log page.");
    return false;
}
void LinuxTunBackend::stopTun()
{
    // Owned pkexec process: pkexec forwards SIGTERM to the sing-box child.
    if (m_state->proc && m_state->proc->state() != QProcess::NotRunning) {
        m_state->proc->terminate();
        if (!waitWithEvents(*m_state->proc, 3000)) {
            m_state->proc->kill();
            waitWithEvents(*m_state->proc, 2000);
        }
        clearTun();
        emitStateChanged();
        return;
    }
    const qint64 pid = (m_state->childPid > 0 ? m_state->childPid : m_state->pid);
    if (pid <= 0)
        return;
    // Adopted pre-core (previous session): elevated kill (prompts once).
    QString program;
    const QStringList args = elevatedProgram(
        {QStringLiteral("/bin/kill"), QString::number(pid)}, program);
    QProcess proc;
    proc.start(program, args);
    if (proc.waitForStarted(3000))
        waitWithEvents(proc, 120000);
    for (int i = 0; i < 8 && pidAlive(pid); ++i)
        sleepWithEvents(250);
    clearTun();
    emitStateChanged();
}
bool LinuxTunBackend::tunRunning() const
{
    if (m_state->proc && m_state->proc->state() == QProcess::Running)
        return true;
    return pidAlive(m_state->pid);
    return false;
}
void LinuxTunBackend::checkAlive()
{
    if (m_state->proc && m_state->proc->state() == QProcess::Running)
        return;
    if (m_state->proc && m_state->proc->state() != QProcess::NotRunning)
        return; // still starting
    if (m_state->pid > 0 && !pidAlive(m_state->pid)) {
        clearTun();
        emitStateChanged();
    }
}
void LinuxTunBackend::adoptTunPid(qint64 pid)
{
    if (pid <= 0)
        return;
    m_state->pid = pid;
    if (pidAlive(pid))
        m_state->timer->start(1000);
    else
        clearTun();
}
bool LinuxTunBackend::ensureTunSudoers(const QString &bundledBinary, QString &error, bool *installAttempted)
{
    if (installAttempted)
        *installAttempted = false;
    // No standing helper on Linux: the pre-core goes through pkexec/sudo
    // per launch (see startTun), so there is nothing to install here.
    Q_UNUSED(bundledBinary);
    error = QStringLiteral("Password-less TUN helper is not used on Linux (pkexec prompt per TUN start).");
    return false;
}
bool LinuxTunBackend::ensurePamTid(QString &error)
{
    Q_UNUSED(error);
    return false;
}
void LinuxTunBackend::removeInstalledHelper()
{
    // No installed helper copy exists on Linux.
}
QString LinuxTunBackend::defaultInterfaceName() const
{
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
    return QString();
}
void LinuxTunBackend::applyInterfaceDns()
{
    // Same idea via systemd-resolved: point the tunnel interface's DNS at
    // the pre-core's hijack address and route all queries (~.) there, so
    // scoped queries to the LAN resolver cannot leak around the tunnel.
    if (!QFileInfo::exists(QStringLiteral("/usr/bin/resolvectl"))) {
        logLineTun(trTun("resolvectl not found; tunnel interface DNS not set, DNS may leak."));
        return;
    }
    m_dnsApplied = true;
    const QString program = QFileInfo::exists(QStringLiteral("/usr/bin/pkexec"))
                                ? QStringLiteral("/usr/bin/pkexec")
                                : QStringLiteral("/usr/bin/sudo");
    QProcess proc;
    proc.start(program,
               {QStringLiteral("sh"), QStringLiteral("-c"),
                QStringLiteral("resolvectl dns utun100 %1 && resolvectl domain utun100 '~.'").arg(m_dnsServer)});
    const bool ok = proc.waitForStarted(3000) && proc.waitForFinished(120000) && proc.exitCode() == 0;
    if (ok)
        logLineTun(trTun("Tunnel interface DNS set (%1).").arg(m_dnsServer));
    else
        logLineTun(trTun("Could not set tunnel interface DNS; DNS may leak."));
}
void LinuxTunBackend::removeInterfaceDns()
{
    if (!m_dnsApplied || !QFileInfo::exists(QStringLiteral("/usr/bin/resolvectl")))
        return;
    m_dnsApplied = false;
    const QString program = QFileInfo::exists(QStringLiteral("/usr/bin/pkexec"))
                                ? QStringLiteral("/usr/bin/pkexec")
                                : QStringLiteral("/usr/bin/sudo");
    QProcess proc;
    proc.start(program, {QStringLiteral("resolvectl"), QStringLiteral("revert"),
                         QStringLiteral("utun100")});
    if (proc.waitForStarted(3000))
        proc.waitForFinished(120000);
}
void LinuxTunBackend::restoreLegacyDns(bool allowElevatedFallback)
{
    // Legacy Wi-Fi DNS backup only ever existed on macOS (pre-0.3.31);
    // Linux DNS is per-interface and reverted in removeInterfaceDns.
    Q_UNUSED(allowElevatedFallback);
}
QString LinuxTunBackend::foreignTunInterface() const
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
                && iface != QStringLiteral("utun100"))
                return iface;
        }
    }
    return QString();
}
#endif // Q_OS_LINUX
