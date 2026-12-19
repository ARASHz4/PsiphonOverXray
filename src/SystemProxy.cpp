#include "SystemProxy.h"

#include <QProcess>

namespace {

QString primaryService()
{
    QProcess proc;
    proc.start(QStringLiteral("/usr/sbin/networksetup"),
               {QStringLiteral("-listallnetworkservices")});
    if (!proc.waitForFinished(10000))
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
#if defined(Q_OS_MACOS)
    QString escaped = shellCmd;
    escaped.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    const QString script =
        QStringLiteral("do shell script \"%1\" with administrator privileges").arg(escaped);
    QProcess proc;
    proc.start(QStringLiteral("/usr/bin/osascript"), {QStringLiteral("-e"), script});
    if (proc.waitForFinished(120000))
        return true;
    error = QString::fromUtf8(proc.readAllStandardError());
    return false;
#else
    Q_UNUSED(shellCmd);
    error = QStringLiteral("System proxy is only supported on macOS");
    return false;
#endif
}

} // namespace

bool SystemProxy::apply(int socksPort, QString &error)
{
#if defined(Q_OS_MACOS)
    const QString service = primaryService();
    const QString shell =
        QStringLiteral("/usr/sbin/networksetup -setsocksfirewallproxy \"%1\" 127.0.0.1 %2 && "
                       "/usr/sbin/networksetup -setsocksfirewallproxystate \"%1\" on")
            .arg(service, QString::number(socksPort));
    return runAdminShell(shell, error);
#else
    Q_UNUSED(socksPort);
    error = QStringLiteral("System proxy is only supported on macOS");
    return false;
#endif
}

bool SystemProxy::remove(QString &error)
{
#if defined(Q_OS_MACOS)
    const QString service = primaryService();
    const QString shell =
        QStringLiteral("/usr/sbin/networksetup -setsocksfirewallproxystate \"%1\" off").arg(service);
    return runAdminShell(shell, error);
#else
    error = QStringLiteral("System proxy is only supported on macOS");
    return false;
#endif
}
