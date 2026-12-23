#include "TunBackend.h"

#include <QCoreApplication>
#include <QFile>
#include <QTimer>

#include "LinuxTunBackend.h"
#include "MacTunBackend.h"
#include "WindowsTunBackend.h"

TunBackend::TunBackend(TunLaunchState *state, const QString &supportDir,
                       std::function<void(const QString &)> outputFn,
                       std::function<void()> stateChangedFn)
    : m_state(state), m_supportDir(supportDir), m_outputFn(std::move(outputFn)),
      m_stateChangedFn(std::move(stateChangedFn))
{
}

QString TunBackend::trTun(const char *en) const
{
    return QCoreApplication::translate("TunManager", en);
}

void TunBackend::emitOutput(const QString &line)
{
    if (m_outputFn)
        m_outputFn(line);
}

void TunBackend::emitStateChanged()
{
    if (m_stateChangedFn)
        m_stateChangedFn();
}

void TunBackend::logLineTun(const QString &line)
{
    if (m_logFn)
        m_logFn(line);
}

void TunBackend::clearTun()
{
    m_state->pid = -1;
    m_state->childPid = -1;
    if (!m_state->corePidPath.isEmpty())
        QFile::remove(m_state->corePidPath);
    if (m_state->timer)
        m_state->timer->stop();
}

TunBackend *createTunBackend(TunLaunchState *state, const QString &supportDir,
                             std::function<void(const QString &)> outputFn,
                             std::function<void()> stateChangedFn)
{
#if defined(Q_OS_MACOS)
    return new MacTunBackend(state, supportDir, std::move(outputFn), std::move(stateChangedFn));
#elif defined(Q_OS_LINUX)
    return new LinuxTunBackend(state, supportDir, std::move(outputFn), std::move(stateChangedFn));
#elif defined(Q_OS_WIN)
    return new WindowsTunBackend(state, supportDir, std::move(outputFn), std::move(stateChangedFn));
#else
    return nullptr;
#endif
}
