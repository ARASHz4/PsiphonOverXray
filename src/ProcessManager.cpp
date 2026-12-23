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
#include <pwd.h>
#include <unistd.h>
#elif defined(Q_OS_LINUX)
#include <cerrno>
#include <csignal>
#include <unistd.h>
#elif defined(Q_OS_WIN)
#include <windows.h>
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

QString bundledVersionOf(const QString &binaryPath)
{
    QProcess proc;
    proc.start(binaryPath, versionArgsFor(binaryPath));
    if (!proc.waitForStarted(3000) || !proc.waitForFinished(5000))
        return QString();
    const QStringList lines = QString::fromUtf8(proc.readAllStandardOutput()).split(QLatin1Char('\n'));
    return lines.isEmpty() ? QString() : lines.first().trimmed();
}

bool sudoProbeOk(const QStringList &args)
{
    QProcess probe;
    QStringList full{QStringLiteral("-n")};
    full += args;
    probe.start(QStringLiteral("/usr/bin/sudo"), full);
    return probe.waitForStarted(3000) && probe.waitForFinished(5000) && probe.exitCode() == 0;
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
    // lacks the quit-time rm rule) mismatch once and get rebuilt.
    if (installedVersion.isEmpty()
        || installedVersion != bundledVersionOf(bundledBinary) + QStringLiteral("-rm1"))
        return false;
    // Probe the exact sudo entry this binary will use.
    if (bundledBinary.contains(QStringLiteral("tun2proxy"))) {
        if (!sudoProbeOk({installed, QStringLiteral("--version")}))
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
    return probe.waitForFinished(5000) && probe.exitCode() == 0;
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
#elif defined(Q_OS_LINUX)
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

#elif defined(Q_OS_WIN)
// Windows TUN helpers: the pre-core runs elevated (UAC "runas") and is not
// a QProcess child, so it is tracked by pid like the macOS daemonizer path.
bool pidAlive(qint64 pid)
{
    if (pid <= 0)
        return false;
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
    if (!h)
        return GetLastError() == ERROR_ACCESS_DENIED; // exists, elevated
    DWORD code = 0;
    const bool ok = GetExitCodeProcess(h, &code) &&
                    code == STILL_ACTIVE;
    CloseHandle(h);
    return ok;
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

QString quotedArg(const QString &value)
{
    QString v = value;
    v.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    return QStringLiteral("\"%1\"").arg(v);
}

// Runs one elevated command via the UAC prompt and waits for it (pumping
// events so the window stays responsive). Returns false if the user
// cancels the prompt or the command fails.
bool runElevatedWait(const QString &file, const QString &params, QString &error)
{
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = reinterpret_cast<LPCWSTR>(file.utf16());
    sei.lpParameters = reinterpret_cast<LPCWSTR>(params.utf16());
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei)) {
        const DWORD err = GetLastError();
        error = (err == ERROR_CANCELLED)
                    ? QStringLiteral("Administrator approval was cancelled.")
                    : QStringLiteral("Failed to launch elevated process (error %1).").arg(static_cast<qulonglong>(err));
        return false;
    }
    HANDLE h = sei.hProcess;
    bool exited = false;
    for (int i = 0; i < 600 && !exited; ++i) {
        if (WaitForSingleObject(h, 100) == WAIT_OBJECT_0)
            exited = true;
        else
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    }
    DWORD code = 1;
    const bool gotCode = exited && GetExitCodeProcess(h, &code);
    CloseHandle(h);
    if (!exited) {
        error = QStringLiteral("Timed out waiting for elevated command.");
        return false;
    }
    if (!gotCode || code != 0) {
        error = QStringLiteral("Elevated command failed (exit %1).").arg(static_cast<qulonglong>(code));
        return false;
    }
    return true;
}

// Starts the TUN pre-core elevated. On success seiOutPid receives its pid
// (ownership passes a still-valid process handle the caller must close).
bool startElevatedTun(const QString &binaryPath, const QString &params, qint64 &outPid, QString &error)
{
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = reinterpret_cast<LPCWSTR>(binaryPath.utf16());
    sei.lpParameters = reinterpret_cast<LPCWSTR>(params.utf16());
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei)) {
        const DWORD err = GetLastError();
        error = (err == ERROR_CANCELLED)
                    ? QStringLiteral("Administrator approval was cancelled.")
                    : QStringLiteral("Failed to launch elevated TUN core (error %1).").arg(static_cast<qulonglong>(err));
        return false;
    }
    outPid = static_cast<qint64>(GetProcessId(sei.hProcess));
    CloseHandle(sei.hProcess);
    return outPid > 0;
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

qint64 ProcessManager::xrayPid() const
{
    return m_xray->state() == QProcess::Running ? m_xray->processId() : -1;
}

qint64 ProcessManager::psiphonPid() const
{
    return m_psiphon->state() == QProcess::Running ? m_psiphon->processId() : -1;
}

bool ProcessManager::engineIsXray() const
{
    return QFileInfo(m_xray->program()).fileName() == QStringLiteral("xray");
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
#if defined(Q_OS_WIN)
        const QFileInfo fiExe(c + QStringLiteral(".exe"));
        if (fiExe.exists())
            return fiExe.absoluteFilePath();
#endif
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
#elif defined(Q_OS_LINUX)
    if (m_tunProc && m_tunProc->state() == QProcess::Running)
        return true;
    return pidAlive(m_tunPid);
#elif defined(Q_OS_WIN)
    if (m_tunProc && m_tunProc->state() == QProcess::Running)
        return true;
    return pidAlive(m_tunPid);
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
#elif defined(Q_OS_LINUX) || defined(Q_OS_WIN)
    if (m_tunProc && m_tunProc->state() == QProcess::Running)
        return;
    if (m_tunProc && m_tunProc->state() != QProcess::NotRunning)
        return; // still starting
    if (m_tunPid > 0 && !pidAlive(m_tunPid)) {
        clearTun();
        emit stateChanged();
    }
#endif
}

bool ProcessManager::ensureTunSudoers(const QString &bundledBinary, QString &error, bool *installAttempted)
{
    if (installAttempted)
        *installAttempted = false;
#if defined(Q_OS_MACOS)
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
    // The rm rule has NO wildcards and an exact argument list: it only ever
    // deletes the helper copy + stamps on clean quit (removeInstalledHelper).
    const QString sudoers =
        QStringLiteral("%1 ALL=(root) NOPASSWD: %2/sing-box run *, %2/tun2proxy *, /bin/kill *, "
                       "/usr/sbin/scutil, "
                       "/usr/sbin/networksetup -setdnsservers *, "
                       "/usr/sbin/networksetup -getdnsservers *, "
                       "/bin/rm -f %2/sing-box %2/tun2proxy %2/VERSION-sing-box %2/VERSION-tun2proxy %2/VERSION")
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
                 shellQuote(version + QStringLiteral("-rm1")), shellQuote(versionFileFor(bundledBinary)),
                 shellQuote(sudoers), shellQuote(tmp));
    QString out;
    if (installAttempted)
        *installAttempted = true;
    if (!runElevatedCapture(shell, out, error))
        return false;
    if (!tunSudoReadyFor(bundledBinary)) {
        error = QStringLiteral("TUN helper setup finished but verification failed.");
        return false;
    }
    emit output(QStringLiteral("Password-less TUN helper installed (one-time setup)."));
    return true;
#elif defined(Q_OS_LINUX)
    // No standing helper on Linux: the pre-core goes through pkexec/sudo
    // per launch (see startTun), so there is nothing to install here.
    Q_UNUSED(bundledBinary);
    error = QStringLiteral("Password-less TUN helper is not used on Linux (pkexec prompt per TUN start).");
    return false;
#elif defined(Q_OS_WIN)
    // No standing helper on Windows: the pre-core is launched elevated
    // via UAC per TUN start (see startTun).
    Q_UNUSED(bundledBinary);
    error = QStringLiteral("Password-less TUN helper is not used on Windows (UAC prompt per TUN start).");
    return false;
#else
    Q_UNUSED(bundledBinary);
    error = QStringLiteral("TUN sudo helper is only supported on macOS.");
    return false;
#endif
}

void ProcessManager::adoptTunPid(qint64 pid)
{
#if defined(Q_OS_MACOS) || defined(Q_OS_LINUX) || defined(Q_OS_WIN)
    if (pid <= 0)
        return;
    m_tunPid = pid;
    if (pidAlive(pid))
        m_tunTimer->start(1000);
    else
        clearTun();
#endif
}

bool ProcessManager::ensurePamTid(QString &error)
{
#if defined(Q_OS_MACOS)
    {
        QFile pam(QStringLiteral("/etc/pam.d/sudo_local"));
        if (pam.open(QIODevice::ReadOnly) && pam.readAll().contains("pam_tid"))
            return true;
    }
    const QString shell =
        QStringLiteral("touch /etc/pam.d/sudo_local && "
                       "(grep -q pam_tid /etc/pam.d/sudo_local || printf '%s\\n' 'auth sufficient pam_tid.so' >> /etc/pam.d/sudo_local)");
    QString out;
    if (!runElevatedCapture(shell, out, error))
        return false;
    emit output(QStringLiteral("Touch ID for sudo enabled (pam_tid)."));
    return true;
#else
    Q_UNUSED(error);
    return false;
#endif
}

void ProcessManager::removeInstalledHelper()
{
#if defined(Q_OS_MACOS)
    const QString dir = QString::fromLatin1(kTunInstalledDir);
    const QStringList files{
        dir + QStringLiteral("/sing-box"),
        dir + QStringLiteral("/tun2proxy"),
        dir + QStringLiteral("/VERSION-sing-box"),
        dir + QStringLiteral("/VERSION-tun2proxy"),
        dir + QStringLiteral("/VERSION"), // legacy pre-0.3.31 stamp
    };
    bool anyPresent = false;
    for (const QString &f : files)
        anyPresent = anyPresent || QFile::exists(f);
    if (!anyPresent)
        return;
    // Exact argv (order matters): matches the single wildcard-free sudoers
    // rm rule. Legacy installs without that rule simply fail here and the
    // copy is refreshed (and later removed) after the next helper rebuild.
    QProcess proc;
    QStringList args{QStringLiteral("-n"), QStringLiteral("/bin/rm"), QStringLiteral("-f")};
    args += files;
    proc.start(QStringLiteral("/usr/bin/sudo"), args);
    if (proc.waitForStarted(3000) && proc.waitForFinished(5000) && proc.exitCode() == 0) {
        emit output(QStringLiteral("Removed TUN helper copy on exit (recreated on next TUN start)."));
    } else {
        emit output(QStringLiteral("Could not remove TUN helper copy on exit; it will be refreshed on next TUN start."));
    }
#endif
}

bool ProcessManager::startTun(const QString &binaryPath, const QString &configPath,
                              const QString &logPath, QString &error, bool allowElevatedFallback)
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
                         {QStringLiteral("-n"), installedPathFor(binaryPath),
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
#elif defined(Q_OS_LINUX)
    if (tunRunning())
        return true;
    clearTun();
    // pkexec (graphical polkit prompt) owns the process; pkexec execs
    // sing-box, so terminate() reaches it and the utun/routes disappear
    // with it. sudo is the fallback when pkexec is absent.
    QString program;
    const QStringList args = elevatedProgram(
        {binaryPath, QStringLiteral("run"), QStringLiteral("-c"), configPath}, program);
    m_tunProc->setProperty("tunLogPath", logPath);
    m_tunProc->start(program, args);
    if (!m_tunProc->waitForStarted(3000)) {
        error = QStringLiteral("Failed to launch TUN core via %1.").arg(program);
        return false;
    }
    m_tunPid = m_tunProc->processId();
    // The elevated prompt may sit open for a while; the pre-core counts as
    // started once it survives the first moments after launch.
    for (int i = 0; i < 1200; ++i) {
        if (m_tunProc->state() != QProcess::Running)
            break;
        if (i >= 20) {
            m_tunTimer->start(1000);
            emit stateChanged();
            return true;
        }
        sleepWithEvents(100);
    }
    clearTun();
    error = QStringLiteral("TUN core exited immediately — see the Log page.");
    return false;
#elif defined(Q_OS_WIN)
    if (tunRunning())
        return true;
    clearTun();
    // Elevated via UAC; not a QProcess child, tracked by pid. sing-box
    // needs wintun.dll next to its binary on Windows.
    const QString params = QStringLiteral("run -c %1").arg(quotedArg(configPath));
    qint64 pid = -1;
    if (!startElevatedTun(binaryPath, params, pid, error))
        return false;
    m_tunPid = pid;
    emit output(QStringLiteral("TUN core started elevated (pid %1); its output is not captured on Windows (no shared log file).").arg(pid));
    for (int i = 0; i < 30; ++i) {
        if (!pidAlive(pid))
            break;
        if (i >= 4) {
            m_tunTimer->start(1000);
            emit stateChanged();
            return true;
        }
        sleepWithEvents(100);
    }
    clearTun();
    error = QStringLiteral("TUN core exited immediately.");
    return false;
#else
    Q_UNUSED(binaryPath); Q_UNUSED(configPath); Q_UNUSED(logPath);
    error = QStringLiteral("TUN mode is only supported on macOS, Windows and Linux in this build.");
    return false;
#endif
}

bool ProcessManager::startTun2Proxy(const QString &binaryPath, int socksPort, const QString &logPath, QString &error,
                                    bool allowElevatedFallback)
{
#if defined(Q_OS_MACOS)
    if (tunRunning())
        return true;
    clearTun();
    const QStringList tunArgs{QStringLiteral("--tun"), QStringLiteral("utun100"),
                              QStringLiteral("--proxy"), QStringLiteral("socks5://127.0.0.1:%1").arg(socksPort),
                              QStringLiteral("--dns"), QStringLiteral("virtual"),
                              QStringLiteral("--dns-addr"), QStringLiteral("1.1.1.1")};
    if (tunSudoReadyFor(binaryPath)) {
        m_tunProc->setProperty("tunLogPath", logPath);
        QStringList args{QStringLiteral("-n"), installedPathFor(binaryPath)};
        args += tunArgs;
        m_tunProc->start(QStringLiteral("/usr/bin/sudo"), args);
        if (!m_tunProc->waitForStarted(3000)) {
            error = QStringLiteral("Failed to launch tun2proxy via sudo.");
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
            error = QStringLiteral("tun2proxy (sudo) exited immediately — see the Log page.");
            return false;
        }
        m_tunTimer->start(1000);
        emit stateChanged();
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
    m_tunPid = pid;
    for (int i = 0; i < 8 && !pidAlive(pid); ++i)
        sleepWithEvents(250);
    if (!pidAlive(pid)) {
        clearTun();
        error = QStringLiteral("tun2proxy exited immediately — see tun-core.log.");
        return false;
    }
    m_tunTimer->start(1000);
    emit stateChanged();
    return true;
#elif defined(Q_OS_LINUX)
    if (tunRunning())
        return true;
    clearTun();
    const QStringList tunArgs{QStringLiteral("--tun"), QStringLiteral("utun100"),
                              QStringLiteral("--proxy"), QStringLiteral("socks5://127.0.0.1:%1").arg(socksPort),
                              QStringLiteral("--dns"), QStringLiteral("virtual"),
                              QStringLiteral("--dns-addr"), QStringLiteral("1.1.1.1")};
    QString program;
    QStringList target{binaryPath};
    target += tunArgs;
    const QStringList args = elevatedProgram(target, program);
    m_tunProc->setProperty("tunLogPath", logPath);
    m_tunProc->start(program, args);
    if (!m_tunProc->waitForStarted(3000)) {
        error = QStringLiteral("Failed to launch tun2proxy via %1.").arg(program);
        return false;
    }
    m_tunPid = m_tunProc->processId();
    for (int i = 0; i < 1200; ++i) {
        if (m_tunProc->state() != QProcess::Running)
            break;
        if (i >= 20) {
            m_tunTimer->start(1000);
            emit stateChanged();
            return true;
        }
        sleepWithEvents(100);
    }
    clearTun();
    error = QStringLiteral("tun2proxy exited immediately — see the Log page.");
    return false;
#elif defined(Q_OS_WIN)
    Q_UNUSED(binaryPath); Q_UNUSED(socksPort); Q_UNUSED(logPath);
    error = QStringLiteral("tun2proxy TUN is not supported on Windows; use the sing-box TUN engine.");
    return false;
#else
    Q_UNUSED(binaryPath); Q_UNUSED(socksPort); Q_UNUSED(logPath);
    error = QStringLiteral("tun2proxy TUN is only supported on macOS and Linux in this build.");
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
#elif defined(Q_OS_LINUX)
    // Owned pkexec process: pkexec forwards SIGTERM to the sing-box child.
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
    emit stateChanged();
#elif defined(Q_OS_WIN)
    const qint64 pid = tunPid();
    if (pid <= 0)
        return;
    HANDLE h = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, static_cast<DWORD>(pid));
    if (!h) {
        emit output(QStringLiteral("Could not open elevated TUN core (pid %1) to stop it; terminate it from Task Manager.").arg(pid));
        clearTun();
        emit stateChanged();
        return;
    }
    TerminateProcess(h, 1);
    WaitForSingleObject(h, 3000);
    CloseHandle(h);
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
