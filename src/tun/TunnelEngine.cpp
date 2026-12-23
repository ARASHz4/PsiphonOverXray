#include "TunnelEngine.h"

#include <QCoreApplication>
#include <QFile>

#include "ProcessManager.h"
#include "TunBackend.h"

TunnelEngine::TunnelEngine(ProcessManager *proc, TunBackend *backend, const QString &supportDir,
                           std::function<void(const QString &)> logFn,
                           std::function<void(const QString &)> errorFn, QObject *parent)
    : QObject(parent), m_proc(proc), m_backend(backend), m_supportDir(supportDir),
      m_logFn(std::move(logFn)), m_errorFn(std::move(errorFn))
{
}

QString TunnelEngine::trTun(const char *en) const
{
    return QCoreApplication::translate("TunManager", en);
}

void TunnelEngine::logLine(const QString &line)
{
    if (m_logFn)
        m_logFn(line);
}

void TunnelEngine::emitError(const QString &message)
{
    if (m_errorFn)
        m_errorFn(message);
}

bool TunnelEngine::checkForeignConflict()
{
    if (!m_backend)
        return false;
    const QString foreign = m_backend->foreignTunInterface();
    if (foreign.isEmpty())
        return false;
    // Another tunnel/VPN owning the default route (e.g. a second utun from
    // another client) fights our routes and blackholes traffic. Fail
    // loudly (caller rolls back to system proxy) instead of silently.
    logLine(trTun("Another TUN/VPN is active (%1); turn it off first.").arg(foreign));
    emitError(trTun("Another TUN/VPN (%1) is active and conflicts with this tunnel; turn it off first.").arg(foreign));
    return true;
}

void TunnelEngine::writePidFile()
{
    QFile pidFile(m_supportDir + QStringLiteral("/tun.pid"));
    if (pidFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
        pidFile.write(QByteArray::number(m_proc->tunPid()));
}
