#include "SystemProxy.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QProcess>

#include "ProcessManager.h"

namespace {

// Chunked wait with event pumping: a plain waitForFinished froze the
// whole window for the duration of every networksetup/gsettings call
// (applying the proxy on Psiphon toggle/connect visibly lagged).
bool waitWithEvents(QProcess &proc, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        if (proc.waitForFinished(100))
            return true;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    }
    return false;
}

bool runProgram(const QString &program, const QStringList &args, QString &error)
{
    QProcess proc;
    prepareHiddenConsoleProcess(&proc);
    proc.start(program, args);
    if (!waitWithEvents(proc, 30000)) {
        error = QStringLiteral("Timeout running ") + program;
        proc.kill();
        proc.waitForFinished(1000);
        return false;
    }
    if (proc.exitCode() == 0)
        return true;
    QString msg = QString::fromUtf8(proc.readAllStandardError()).trimmed();
    if (msg.isEmpty())
        msg = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    error = msg.isEmpty() ? QStringLiteral("Exit code %1").arg(proc.exitCode()) : msg;
    return false;
}

#if defined(Q_OS_MACOS)
QString primaryService()
{
    QProcess proc;
    proc.start(QStringLiteral("/usr/sbin/networksetup"),
               {QStringLiteral("-listallnetworkservices")});
    if (!waitWithEvents(proc, 10000))
        return QStringLiteral("Wi-Fi");
    const QStringList lines = QString::fromUtf8(proc.readAllStandardOutput()).split(QLatin1Char('\n'));
    QStringList enabled;
    for (int i = 1; i < lines.size(); ++i) {
        QString s = lines.at(i).trimmed();
        if (s.isEmpty() || s.startsWith(QLatin1Char('*')))
            continue; // skip header and disabled services
        enabled.append(s);
    }
    // Prefer Wi-Fi (the service actually in use); the first listed service
    // is often an unused Thunderbolt/Ethernet bridge.
    if (enabled.contains(QStringLiteral("Wi-Fi")))
        return QStringLiteral("Wi-Fi");
    return enabled.isEmpty() ? QStringLiteral("Wi-Fi") : enabled.first();
}

bool runAdminShell(const QString &shellCmd, QString &error)
{
    QString escaped = shellCmd;
    escaped.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    const QString script =
        QStringLiteral("do shell script \"%1\" with administrator privileges").arg(escaped);
    QProcess proc;
    proc.start(QStringLiteral("/usr/bin/osascript"), {QStringLiteral("-e"), script});
    // Chunked wait with event pumping: a plain waitForFinished here froze
    // the whole window for the duration of the password prompt.
    QElapsedTimer timer;
    timer.start();
    bool finished = false;
    while (timer.elapsed() < 120000) {
        if (proc.waitForFinished(100)) {
            finished = true;
            break;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    }
    if (finished && proc.exitCode() == 0)
        return true;
    if (!finished)
        proc.kill();
    error = QString::fromUtf8(proc.readAllStandardError()).trimmed();
    if (error.isEmpty())
        error = QStringLiteral("Administrator approval failed or timed out.");
    return false;
}
#endif

#if defined(Q_OS_WIN)
const char *kWinInetKey = "HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings";

void notifyWinInetChanged()
{
    const QString ps =
        QStringLiteral("Add-Type -Namespace WinInet -Name NativeMethods -MemberDefinition "
                       "'[DllImport(\"wininet.dll\", SetLastError=true)] public static extern bool "
                       "InternetSetOption(IntPtr hInternet, int dwOption, IntPtr lpBuffer, int dwBufferLength);'; "
                       "[WinInet.NativeMethods]::InternetSetOption([IntPtr]::Zero, 39, [IntPtr]::Zero, 0) | Out-Null; "
                       "[WinInet.NativeMethods]::InternetSetOption([IntPtr]::Zero, 37, [IntPtr]::Zero, 0) | Out-Null");
    QProcess proc;
    prepareHiddenConsoleProcess(&proc);
    proc.start(QStringLiteral("powershell.exe"),
               {QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
                QStringLiteral("-Command"), ps});
    proc.waitForFinished();
}
#endif

} // namespace

bool SystemProxy::apply(int socksPort, QString &error)
{
#if defined(Q_OS_MACOS)
    const QString service = primaryService();
    // Try networksetup directly first. On a typical admin Mac
    // with "Require an administrator password to access system-wide
    // preferences" off, this succeeds without any password prompt. Only
    // fall back to an elevated shell when authorization is actually denied.
    QString directError;
    const bool directOk =
        runProgram(QStringLiteral("/usr/sbin/networksetup"),
                   {QStringLiteral("-setsocksfirewallproxy"), service, QStringLiteral("127.0.0.1"),
                    QString::number(socksPort)},
                   directError) &&
        runProgram(QStringLiteral("/usr/sbin/networksetup"),
                   {QStringLiteral("-setsocksfirewallproxystate"), service, QStringLiteral("on")},
                   directError);
    if (directOk)
        return true;
    const QString shell =
        QStringLiteral("/usr/sbin/networksetup -setsocksfirewallproxy \"%1\" 127.0.0.1 %2 && "
                       "/usr/sbin/networksetup -setsocksfirewallproxystate \"%1\" on")
            .arg(service, QString::number(socksPort));
    return runAdminShell(shell, error);
#elif defined(Q_OS_WIN)
    // Per-user proxy (HKCU) — no administrator rights required.
    if (!runProgram(QStringLiteral("reg.exe"),
                    {QStringLiteral("add"), QString::fromLatin1(kWinInetKey),
                     QStringLiteral("/v"), QStringLiteral("ProxyServer"),
                     QStringLiteral("/t"), QStringLiteral("REG_SZ"),
                     QStringLiteral("/d"), QStringLiteral("socks=127.0.0.1:%1").arg(socksPort),
                     QStringLiteral("/f")},
                    error))
        return false;
    if (!runProgram(QStringLiteral("reg.exe"),
                    {QStringLiteral("add"), QString::fromLatin1(kWinInetKey),
                     QStringLiteral("/v"), QStringLiteral("ProxyEnable"),
                     QStringLiteral("/t"), QStringLiteral("REG_DWORD"),
                     QStringLiteral("/d"), QStringLiteral("1"),
                     QStringLiteral("/f")},
                    error))
        return false;
    notifyWinInetChanged();
    return true;
#elif defined(Q_OS_LINUX)
    // GNOME system proxy (gsettings). No root required for the desktop session.
    const QString mode = QStringLiteral("org.gnome.system.proxy.mode");
    const QString socks = QStringLiteral("org.gnome.system.proxy.socks");
    if (!runProgram(QStringLiteral("gsettings"),
                    {QStringLiteral("set"), mode, QStringLiteral("manual")}, error))
        return false;
    if (!runProgram(QStringLiteral("gsettings"),
                    {QStringLiteral("set"), socks, QStringLiteral("host"), QStringLiteral("127.0.0.1")}, error))
        return false;
    if (!runProgram(QStringLiteral("gsettings"),
                    {QStringLiteral("set"), socks, QStringLiteral("port"), QString::number(socksPort)}, error))
        return false;
    runProgram(QStringLiteral("gsettings"),
               {QStringLiteral("set"), socks, QStringLiteral("use-authentication"), QStringLiteral("false")},
               error);
    return true;
#else
    Q_UNUSED(socksPort);
    error = QStringLiteral("System proxy is only supported on macOS, Windows and Linux");
    return false;
#endif
}

bool SystemProxy::remove(QString &error)
{
#if defined(Q_OS_MACOS)
    const QString service = primaryService();
    // See apply(): direct networksetup first, elevated shell as fallback.
    QString directError;
    if (runProgram(QStringLiteral("/usr/sbin/networksetup"),
                   {QStringLiteral("-setsocksfirewallproxystate"), service, QStringLiteral("off")},
                   directError))
        return true;
    const QString shell =
        QStringLiteral("/usr/sbin/networksetup -setsocksfirewallproxystate \"%1\" off").arg(service);
    return runAdminShell(shell, error);
#elif defined(Q_OS_WIN)
    if (!runProgram(QStringLiteral("reg.exe"),
                    {QStringLiteral("add"), QString::fromLatin1(kWinInetKey),
                     QStringLiteral("/v"), QStringLiteral("ProxyEnable"),
                     QStringLiteral("/t"), QStringLiteral("REG_DWORD"),
                     QStringLiteral("/d"), QStringLiteral("0"),
                     QStringLiteral("/f")},
                    error))
        return false;
    notifyWinInetChanged();
    return true;
#elif defined(Q_OS_LINUX)
    return runProgram(QStringLiteral("gsettings"),
                      {QStringLiteral("set"), QStringLiteral("org.gnome.system.proxy.mode"),
                       QStringLiteral("none")},
                      error);
#else
    error = QStringLiteral("System proxy is only supported on macOS, Windows and Linux");
    return false;
#endif
}
