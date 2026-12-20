#include "ProcessManager.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QThread>
#include <QTimer>

#if defined(Q_OS_MACOS)
#include <cerrno>
#include <csignal>
#include <unistd.h>
#endif

namespace {
void onReadyRead(ProcessManager *self, QProcess *p)
{
    // Buffer partial lines: notices must be matched per complete line.
    QString buf = p->property("lineBuffer").toString() +
                  QString::fromUtf8(p->readAllStandardOutput());
    const QStringList lines = buf.split(QLatin1Char('\n'));
    p->setProperty("lineBuffer", lines.last());
    static const QRegularExpression re(QStringLiteral("\"serverRegion\"\\s*:\\s*\"([A-Z]+)\""));
    for (int i = 0; i < lines.size() - 1; ++i) {
        const QString line = lines.at(i).trimmed();
        if (line.isEmpty())
            continue;
        emit self->output(line);
        // The sudo TUN core's output also goes to its log file (the UI log
        // alone is not enough to debug a dead tunnel afterwards).
        const QString tunLog = p->property("tunLogPath").toString();
        if (!tunLog.isEmpty()) {
            QFile lf(tunLog);
            if (lf.open(QIODevice::WriteOnly | QIODevice::Append)) {
                lf.write(line.toUtf8());
                lf.write("\n");
            }
        }
        // Psiphon emits a ConnectedServerRegion notice once its tunnel is up.
        if (p->property("isPsiphon").toBool()) {
            const auto match = re.match(line);
            if (match.hasMatch())
                emit self->connectedRegion(match.captured(1));
        }
    }
}
#if defined(Q_OS_MACOS)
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

const char *kTunInstalledBin = "/usr/local/lib/psiphonoverxray/sing-box";
const char *kTunInstalledDir = "/usr/local/lib/psiphonoverxray";

QString bundledSingBoxVersion(const QString &binaryPath)
{
    QProcess proc;
    proc.start(binaryPath, {QStringLiteral("version")});
    if (!proc.waitForStarted(3000) || !proc.waitForFinished(5000))
        return QString();
    const QStringList lines = QString::fromUtf8(proc.readAllStandardOutput()).split(QLatin1Char('\n'));
    return lines.isEmpty() ? QString() : lines.first().trimmed();
}

bool tunSudoReadyFor(const QString &bundledBinary)
{
    QFileInfo installed(QString::fromLatin1(kTunInstalledBin));
    if (!installed.isExecutable())
        return false;
    QFile versionFile(QString::fromLatin1(kTunInstalledDir) + QStringLiteral("/VERSION"));
    if (!versionFile.open(QIODevice::ReadOnly))
        return false;
    const QString installedVersion = QString::fromUtf8(versionFile.readAll()).trimmed();
    if (installedVersion.isEmpty() || installedVersion != bundledSingBoxVersion(bundledBinary))
        return false;
    // Also requires the networksetup entries (TUN system-DNS switching);
    // older installs lack them and must be refreshed once.
    QProcess probe;
    probe.start(QStringLiteral("/usr/bin/sudo"),
                {QStringLiteral("-n"), QStringLiteral("/usr/sbin/networksetup"),
                 QStringLiteral("-getdnsservers"), QStringLiteral("Wi-Fi")});
    return probe.waitForStarted(3000) && probe.waitForFinished(5000) && probe.exitCode() == 0;
}

qint64 childPidOf(qint64 parentPid)
{
    QProcess proc;
    proc.start(QStringLiteral("/usr/bin/pgrep"), {QStringLiteral("-P"), QString::number(parentPid)});
    if (!proc.waitForStarted(3000) || !proc.waitForFinished(3000))
        return -1;
    bool okNum = false;
    const qint64 pid = QString::fromUtf8(proc.readAllStandardOutput()).split(QLatin1Char('\n')).first().trimmed().toLongLong(&okNum);
    return okNum ? pid : -1;
}
#endif
} // namespace

ProcessManager::ProcessManager(QObject *parent)
    : QObject(parent), m_xray(new QProcess(this)), m_psiphon(new QProcess(this)), m_tunProc(new QProcess(this))
{
    m_tunTimer = new QTimer(this);
    connect(m_tunTimer, &QTimer::timeout, this, &ProcessManager::checkTunAlive);
    m_psiphon->setProperty("isPsiphon", true);
    for (QProcess *p : {m_xray, m_psiphon, m_tunProc}) {
        p->setProcessChannelMode(QProcess::MergedChannels);
        connect(p, &QProcess::readyReadStandardOutput, this, [this, p]() { onReadyRead(this, p); });
        connect(p, &QProcess::stateChanged, this, [this](QProcess::ProcessState) { emit stateChanged(); });
    }
}

bool ProcessManager::xrayRunning() const
{
    // The TUN pre-core counts as part of the engine: tunnel traffic flows
    // through it, so the UI must not report "disconnected" while it is up.
    return m_xray->state() == QProcess::Running || tunRunning();
}

bool ProcessManager::psiphonRunning() const
{
    return m_psiphon->state() == QProcess::Running;
}

QString ProcessManager::findBinary(const QString &name) const
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        appDir + QStringLiteral("/../Resources/") + name,
        appDir + QStringLiteral("/") + name,
        QDir::currentPath() + QStringLiteral("/resources/") + name,
        QStringLiteral("/opt/homebrew/bin/") + name,
        QStringLiteral("/usr/local/bin/") + name,
    };
    for (const QString &c : candidates) {
        QFileInfo fi(c);
        if (fi.exists() && fi.isExecutable())
            return fi.absoluteFilePath();
    }
    return QString();
}

bool ProcessManager::startXray(const QString &binaryPath, const QString &configPath)
{
    if (m_xray->state() == QProcess::Running)
        return true;
    m_xray->start(binaryPath, {QStringLiteral("run"), QStringLiteral("-config"), configPath});
    return m_xray->waitForStarted(3000);
}

bool ProcessManager::startPsiphon(const QString &binaryPath, const QString &configPath,
                                  const QString &workDir)
{
    if (m_psiphon->state() == QProcess::Running)
        return true;
    m_psiphon->setWorkingDirectory(workDir);
    m_psiphon->start(binaryPath, {QStringLiteral("-config"), configPath});
    return m_psiphon->waitForStarted(3000);
}

void ProcessManager::restartPsiphon(const QString &binaryPath, const QString &configPath,
                                    const QString &workDir)
{
    if (m_psiphon->state() == QProcess::Running) {
        m_psiphon->terminate();
        if (!m_psiphon->waitForFinished(3000)) {
            m_psiphon->kill();
            m_psiphon->waitForFinished(3000);
        }
    }
    startPsiphon(binaryPath, configPath, workDir);
}

void ProcessManager::restartXray(const QString &binaryPath, const QString &configPath)
{
    if (m_xray->state() == QProcess::Running) {
        m_xray->terminate();
        if (!m_xray->waitForFinished(3000)) {
            m_xray->kill();
            m_xray->waitForFinished(3000);
        }
    }
    startXray(binaryPath, configPath);
}

bool ProcessManager::startEngine(const QString &binaryPath, const QStringList &args)
{
    if (m_xray->state() == QProcess::Running)
        return true;
    m_xray->start(binaryPath, args);
    return m_xray->waitForStarted(3000);
}

void ProcessManager::restartEngine(const QString &binaryPath, const QStringList &args)
{
    if (m_xray->state() == QProcess::Running) {
        m_xray->terminate();
        if (!m_xray->waitForFinished(3000)) {
            m_xray->kill();
            m_xray->waitForFinished(3000);
        }
    }
    startEngine(binaryPath, args);
}

void ProcessManager::stopPsiphon()
{
    if (m_psiphon->state() != QProcess::NotRunning) {
        m_psiphon->terminate();
        if (!m_psiphon->waitForFinished(3000)) {
            m_psiphon->kill();
            m_psiphon->waitForFinished(3000);
        }
    }
    emit stateChanged();
}

bool ProcessManager::tunRunning() const
{
#if defined(Q_OS_MACOS)
    if (m_tunProc && m_tunProc->state() == QProcess::Running)
        return true;
    if (m_tunPid <= 0)
        return false;
    if (::kill(static_cast<pid_t>(m_tunPid), 0) == 0)
        return true;
    return errno == EPERM;
#else
    return false;
#endif
}

void ProcessManager::clearTun()
{
    m_tunPid = -1;
    m_tunChildPid = -1;
    if (!m_tunCorePidPath.isEmpty())
        QFile::remove(m_tunCorePidPath);
    if (m_tunTimer)
        m_tunTimer->stop();
}

void ProcessManager::checkTunAlive()
{
#if defined(Q_OS_MACOS)
    if (m_tunProc && m_tunProc->state() == QProcess::Running) {
        if (m_tunChildPid <= 0)
            m_tunChildPid = childPidOf(m_tunPid);
        return;
    }
    if (m_tunProc && m_tunProc->state() != QProcess::NotRunning)
        return; // still starting
    if (m_tunPid > 0 && !pidAlive(m_tunPid)) {
        clearTun();
        emit stateChanged();
    }
#endif
}

bool ProcessManager::ensureTunSudoers(const QString &bundledBinary, QString &error)
{
#if defined(Q_OS_MACOS)
    if (tunSudoReadyFor(bundledBinary))
        return true;
    const QString user = QString::fromLocal8Bit(qgetenv("USER")).trimmed();
    const QString version = bundledSingBoxVersion(bundledBinary);
    if (user.isEmpty() || version.isEmpty()) {
        error = QStringLiteral("Cannot determine user or sing-box version for TUN helper setup.");
        return false;
    }
    const QString installed = QString::fromLatin1(kTunInstalledBin);
    const QString dir = QString::fromLatin1(kTunInstalledDir);
    // Single line (no embedded newline: AppleScript strings cannot span lines).
    const QString sudoers =
        QStringLiteral("%1 ALL=(root) NOPASSWD: %2 run *, /bin/kill *, "
                       "/usr/sbin/networksetup -setdnsservers *, "
                       "/usr/sbin/networksetup -getdnsservers *")
            .arg(user, installed);
    const QString tmp = QStringLiteral("/tmp/psiphonoverxray.sudoers.tmp");
    // NOTE: %s must stay a bare %s (no %%): QString::arg only replaces
    // %1..%99, so %%s reaches printf literally and writes "%s" into the
    // files (which broke the version check and the sudoers content).
    const QString shell =
        QStringLiteral("install -d -m 0755 %1 && cp %2 %3 && chown root:wheel %3 && chmod 0755 %3 && "
                       "printf '%s' %4 > %5 && printf '%s\\n' %6 > %7 && visudo -c -f %7 >/dev/null && "
                       "install -m 0440 %7 /etc/sudoers.d/psiphonoverxray && rm -f %7")
            .arg(shellQuote(dir), shellQuote(bundledBinary), shellQuote(installed),
                 shellQuote(version), shellQuote(dir + QStringLiteral("/VERSION")),
                 shellQuote(sudoers), shellQuote(tmp));
    QString out;
    if (!runElevatedCapture(shell, out, error))
        return false;
    if (!tunSudoReadyFor(bundledBinary)) {
        error = QStringLiteral("TUN helper setup finished but verification failed.");
        return false;
    }
    emit output(QStringLiteral("Password-less TUN helper installed (one-time setup)."));
    return true;
#else
    Q_UNUSED(bundledBinary);
    error = QStringLiteral("TUN sudo helper is only supported on macOS.");
    return false;
#endif
}

void ProcessManager::adoptTunPid(qint64 pid)
{
#if defined(Q_OS_MACOS)
    if (pid <= 0)
        return;
    m_tunPid = pid;
    if (pidAlive(pid))
        m_tunTimer->start(1000);
    else
        clearTun();
#endif
}

bool ProcessManager::startTun(const QString &binaryPath, const QString &configPath,
                              const QString &logPath, QString &error)
{
#if defined(Q_OS_MACOS)
    if (tunRunning())
        return true;
    clearTun();

    // Password-less path: root-owned sing-box copy + narrow sudoers rule
    // (see ensureTunSudoers). Owned by QProcess via sudo, so start/stop
    // never prompt again. Falls through to the osascript daemonizer when
    // the helper is not installed.
    if (tunSudoReadyFor(binaryPath)) {
        m_tunProc->setProperty("tunLogPath", logPath);
        m_tunProc->start(QStringLiteral("/usr/bin/sudo"),
                         {QStringLiteral("-n"), QString::fromLatin1(kTunInstalledBin),
                          QStringLiteral("run"), QStringLiteral("-c"), configPath});
        if (!m_tunProc->waitForStarted(3000)) {
            error = QStringLiteral("Failed to launch TUN core via sudo.");
            return false;
        }
        m_tunPid = m_tunProc->processId();
        for (int i = 0; i < 20 && m_tunChildPid <= 0; ++i) {
            m_tunChildPid = childPidOf(m_tunPid);
            if (m_tunChildPid <= 0 && m_tunProc->state() != QProcess::Running)
                break;
            if (m_tunChildPid <= 0)
                sleepWithEvents(100);
        }
        if (m_tunProc->state() != QProcess::Running) {
            clearTun();
            error = QStringLiteral("TUN core (sudo) exited immediately — see the Log page.");
            return false;
        }
        m_tunTimer->start(1000);
        emit stateChanged();
        return true;
    }

    // Daemonize with a double-fork + setsid via python3. Plain `nohup ... &`
    // does NOT survive here: under osascript's shell macOS nohup fails with
    // "can't detach from console" and the core dies with the shell, so no
    // utun is ever created. The daemon writes its own pid to a pidfile.
    const QString dir = QFileInfo(logPath).absolutePath();
    const QString scriptPath = dir + QStringLiteral("/tun-daemonize.py");
    const QString pidFilePath = dir + QStringLiteral("/tun-core.pid");
    m_tunCorePidPath = pidFilePath;
    QFile::remove(pidFilePath);
    {
        QFile script(scriptPath);
        if (!script.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            error = QStringLiteral("Cannot write TUN daemonizer script.");
            return false;
        }
        script.write(
            "import os, sys\n"
            "binary, config, log, pidfile = sys.argv[1:5]\n"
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
            "os.execv(binary, [binary, 'run', '-c', config])\n");
    }
    const QString shell = QStringLiteral("/usr/bin/python3 %1 %2 %3 %4 %5")
                              .arg(shellQuote(scriptPath), shellQuote(binaryPath), shellQuote(configPath),
                                   shellQuote(logPath), shellQuote(pidFilePath));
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
    m_tunPid = pid;
    for (int i = 0; i < 8 && !pidAlive(pid); ++i)
        sleepWithEvents(250);
    if (!pidAlive(pid)) {
        clearTun();
        error = QStringLiteral("TUN core exited immediately — see tun-core.log.");
        return false;
    }
    m_tunTimer->start(1000);
    emit stateChanged();
    return true;
#else
    Q_UNUSED(binaryPath); Q_UNUSED(configPath); Q_UNUSED(logPath);
    error = QStringLiteral("TUN mode is only supported on macOS in this build.");
    return false;
#endif
}

void ProcessManager::stopTun()
{
#if defined(Q_OS_MACOS)
    // Owned sudo process: terminating it makes sudo forward the signal to
    // the sing-box child — no password prompt.
    if (m_tunProc && m_tunProc->state() != QProcess::NotRunning) {
        m_tunProc->terminate();
        if (!waitWithEvents(*m_tunProc, 3000)) {
            m_tunProc->kill();
            waitWithEvents(*m_tunProc, 2000);
        }
        clearTun();
        emit stateChanged();
        return;
    }
    const qint64 pid = tunPid();
    if (pid <= 0)
        return;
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
            clearTun();
            emit stateChanged();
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
    clearTun();
    emit stateChanged();
#endif
}

void ProcessManager::stopAll()
{
    stopTun(); // remove utun routes before the engine underneath disappears
    for (QProcess *p : {m_psiphon, m_xray}) {
        if (p->state() != QProcess::NotRunning) {
            p->terminate();
            if (!p->waitForFinished(3000)) {
                p->kill();
                p->waitForFinished(3000);
            }
        }
    }
    emit stateChanged();
}
