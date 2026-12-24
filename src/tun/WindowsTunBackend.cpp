#include "WindowsTunBackend.h"
#if defined(Q_OS_WIN)

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QThread>
#include <QTimer>
#include <windows.h>

#include "ProcessManager.h"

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

// Single-quoted PowerShell literal (internal single quotes doubled).
QString psLiteral(const QString &value)
{
    QString v = value;
    v.replace(QLatin1Char('\''), QStringLiteral("''"));
    return QStringLiteral("'%1'").arg(v);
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
    Q_UNUSED(logPath);
    Q_UNUSED(allowElevatedFallback);
    if (tunRunning())
        return true;
    clearTun();
    // One elevated PowerShell session (a single UAC prompt) starts the
    // pre-core, waits for the utun100 adapter, applies the per-interface
    // DNS and writes the core pid to a file. Starting the core and setting
    // DNS used to be two separate elevated launches. The core is not a
    // QProcess child, so it is tracked by pid; sing-box needs wintun.dll
    // next to its binary on Windows.
    const QString pidFilePath = m_supportDir + QStringLiteral("/tun-elevated.pid");
    QFile::remove(pidFilePath);
    // Xray TUN exception: queries addressed to Xray's TUN DNS address are
    // never answered on Windows (verified live against Xray 26.12.22:
    // packets to it enter the tun subnet/ping replies, but Xray never
    // processes them, with the DNS address inside or outside the gateway
    // subnet), while port-53 traffic to any other destination is captured
    // by the dns-out rule. So for the Xray pre-core do not point the
    // interface DNS at the tunnel address (XrayTunnel::applyScopedDns
    // also skips it on Windows); the resolver's LAN-DNS queries are
    // captured by that rule instead.
    const bool isXrayCore =
        QFileInfo(binaryPath).baseName().compare(QStringLiteral("xray"), Qt::CaseInsensitive) == 0;
    QString script = QStringLiteral(
        "$p = Start-Process -FilePath %1 -ArgumentList 'run','-c',%2 -PassThru -WindowStyle Hidden; "
        "$p.Id | Set-Content -Encoding Ascii %3")
        .arg(psLiteral(binaryPath), psLiteral(configPath), psLiteral(pidFilePath));
    if (!isXrayCore) {
        script += QStringLiteral(
            "; for ($i = 0; $i -lt 75; $i++) { if ((Get-NetAdapter -Name 'utun100' -ErrorAction SilentlyContinue).Status -eq 'Up') { break }; Start-Sleep -Milliseconds 200 }; "
            "netsh interface ip set dnsservers name=utun100 static %1 primary | Out-Null")
            .arg(m_dnsServer);
    }
    const QString params = QStringLiteral("-NoProfile -NonInteractive -Command \"%1\"").arg(script);
    QString scriptError;
    if (!runElevatedWait(QStringLiteral("powershell.exe"), params, scriptError)) {
        error = scriptError;
        return false;
    }
    qint64 pid = -1;
    QFile pidFile(pidFilePath);
    if (pidFile.open(QIODevice::ReadOnly)) {
        pid = QString::fromUtf8(pidFile.readAll()).trimmed().toLongLong();
        pidFile.close();
    }
    QFile::remove(pidFilePath);
    if (pid > 0) {
        m_dnsApplied = !isXrayCore; // batched into the elevated start above (Xray: skipped, see above)
    } else {
        // The PowerShell launch produced no pid (e.g. execution policy):
        // fall back to the direct elevated launch; DNS then keeps its own
        // separate elevated path in applyInterfaceDns().
        QString fallbackError;
        if (!startElevatedTun(binaryPath, QStringLiteral("run -c %1").arg(quotedArg(configPath)), pid,
                              fallbackError)) {
            error = fallbackError;
            return false;
        }
        m_dnsApplied = false;
    }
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
    m_dnsApplied = false;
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
    if (pid <= 0 && !m_dnsApplied)
        return;
    // The pre-core runs elevated, so TerminateProcess from this
    // medium-integrity process cannot touch it (the old code gave up and
    // left the core running orphaned). Stop + DNS revert run in one
    // elevated PowerShell: a single prompt, and the core actually dies.
    QString script;
    if (pid > 0)
        script = QStringLiteral("Stop-Process -Id %1 -Force -ErrorAction SilentlyContinue; ").arg(pid);
    script += QStringLiteral("netsh interface ip set dnsservers name=utun100 dhcp | Out-Null");
    const QString params = QStringLiteral("-NoProfile -NonInteractive -Command \"%1\"").arg(script);
    QString error;
    if (!runElevatedWait(QStringLiteral("powershell.exe"), params, error)) {
        // Approval declined/failed: keep tracking the still-running core
        // instead of pretending it stopped.
        emitOutput(QStringLiteral("Stopping the elevated TUN core was not approved; it is still running (pid %1).").arg(pid));
        emitStateChanged();
        return;
    }
    m_dnsApplied = false;
    clearTun();
    emitStateChanged();
}
bool WindowsTunBackend::tunRunning() const
{
    if (m_state->proc && m_state->proc->state() == QProcess::Running)
        return true;
    return pidAlive(m_state->pid);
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
void WindowsTunBackend::removeInstalledHelper()
{
    // No installed helper copy exists on Windows.
}
QString WindowsTunBackend::defaultInterfaceName() const
{
    // Default-route adapter alias (e.g. "Wi-Fi"): same anti-loop bind.
    QProcess ps;
    prepareHiddenConsoleProcess(&ps);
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
    if (m_dnsApplied) {
        // Already applied inside the elevated TUN start (batched: one UAC
        // prompt for core start + DNS); just report it like the old path.
        logLineTun(trTun("Tunnel interface DNS set (%1).").arg(m_dnsServer));
        return;
    }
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
    const qint64 pid = (m_state->childPid > 0 ? m_state->childPid : m_state->pid);
    if (pid > 0 && pidAlive(pid)) {
        // Stop was declined (or has not run yet): never pull the DNS
        // setting out from under a still-running core. The batched stop
        // reverts DNS itself once the core is gone.
        logLineTun(trTun("TUN core is still running; interface DNS left in place."));
        return;
    }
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
