#include "WindowsTunBackend.h"
#if defined(Q_OS_WIN)

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QProcess>
#include <QThread>
#include <QTimer>
#include <windows.h>

namespace {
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
} // namespace

bool WindowsTunBackend::startTun(const QString &binaryPath, const QString &configPath,
                               const QString &logPath, QString &error, bool allowElevatedFallback)
{
    if (tunRunning())
        return true;
    clearTun();
    // Elevated via UAC; not a QProcess child, tracked by pid. sing-box
    // needs wintun.dll next to its binary on Windows.
    const QString params = QStringLiteral("run -c %1").arg(quotedArg(configPath));
    qint64 pid = -1;
    if (!startElevatedTun(binaryPath, params, pid, error))
        return false;
    m_state->pid = pid;
    emitOutput(QStringLiteral("TUN core started elevated (pid %1); its output is not captured on Windows (no shared log file).").arg(pid));
    for (int i = 0; i < 30; ++i) {
        if (!pidAlive(pid))
            break;
        if (i >= 4) {
            m_state->timer->start(1000);
            emitStateChanged();
            return true;
        }
        sleepWithEvents(100);
    }
    clearTun();
    error = QStringLiteral("TUN core exited immediately.");
    return false;
}
bool WindowsTunBackend::startTun2Proxy(const QString &binaryPath, int socksPort, const QString &logPath, QString &error,
                                   bool allowElevatedFallback)
{
    Q_UNUSED(binaryPath); Q_UNUSED(socksPort); Q_UNUSED(logPath);
    error = QStringLiteral("tun2proxy TUN is not supported on Windows; use the sing-box TUN engine.");
    return false;
}
void WindowsTunBackend::stopTun()
{
    const qint64 pid = (m_state->childPid > 0 ? m_state->childPid : m_state->pid);
    if (pid <= 0)
        return;
    HANDLE h = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, static_cast<DWORD>(pid));
    if (!h) {
        emitOutput(QStringLiteral("Could not open elevated TUN core (pid %1) to stop it; terminate it from Task Manager.").arg(pid));
        clearTun();
        emitStateChanged();
        return;
    }
    TerminateProcess(h, 1);
    WaitForSingleObject(h, 3000);
    CloseHandle(h);
    clearTun();
    emitStateChanged();
}
bool WindowsTunBackend::tunRunning() const
{
    if (m_state->proc && m_state->proc->state() == QProcess::Running)
        return true;
    return pidAlive(m_state->pid);
    return false;
}
void WindowsTunBackend::checkAlive()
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
void WindowsTunBackend::adoptTunPid(qint64 pid)
{
    if (pid <= 0)
        return;
    m_state->pid = pid;
    if (pidAlive(pid))
        m_state->timer->start(1000);
    else
        clearTun();
}
bool WindowsTunBackend::ensureTunSudoers(const QString &bundledBinary, QString &error, bool *installAttempted)
{
    if (installAttempted)
        *installAttempted = false;
    // No standing helper on Windows: the pre-core is launched elevated
    // via UAC per TUN start (see startTun).
    Q_UNUSED(bundledBinary);
    error = QStringLiteral("Password-less TUN helper is not used on Windows (UAC prompt per TUN start).");
    return false;
}
bool WindowsTunBackend::ensurePamTid(QString &error)
{
    Q_UNUSED(error);
    return false;
}
void WindowsTunBackend::removeInstalledHelper()
{
    // No installed helper copy exists on Windows.
}
QString WindowsTunBackend::defaultInterfaceName() const
{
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
    return QString();
}
void WindowsTunBackend::applyInterfaceDns()
{
    // Point the wintun adapter's DNS at the pre-core hijack address so the
    // Windows resolver sends its queries into the tunnel.
    m_dnsApplied = true;
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = L"netsh.exe";
    const QString params = QStringLiteral("interface ip set dnsservers name=\"utun100\" static %1 primary").arg(m_dnsServer);
    sei.lpParameters = reinterpret_cast<LPCWSTR>(params.utf16());
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei)) {
        logLineTun(trTun("Could not set tunnel interface DNS; DNS may leak."));
        return;
    }
    HANDLE h = sei.hProcess;
    for (int i = 0; i < 300 && WaitForSingleObject(h, 100) != WAIT_OBJECT_0; ++i)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    DWORD code = 1;
    GetExitCodeProcess(h, &code);
    CloseHandle(h);
    if (code == 0)
        logLineTun(trTun("Tunnel interface DNS set (%1).").arg(m_dnsServer));
    else
        logLineTun(trTun("Could not set tunnel interface DNS; DNS may leak."));
}
void WindowsTunBackend::removeInterfaceDns()
{
    if (!m_dnsApplied)
        return;
    m_dnsApplied = false;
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
}
void WindowsTunBackend::restoreLegacyDns(bool allowElevatedFallback)
{
    // Legacy Wi-Fi DNS backup only ever existed on macOS (pre-0.3.31);
    // Windows DNS is per-interface and reverted in removeInterfaceDns.
    Q_UNUSED(allowElevatedFallback);
}
QString WindowsTunBackend::foreignTunInterface() const
{
    return QString(); // no foreign-route check on Windows (previous behavior)
}
#endif // Q_OS_WIN
