#include "TunManager.h"

#include <QDateTime>

#include "ProcessManager.h"
#include "tun/SingBoxTunnel.h"
#include "tun/Tun2ProxyTunnel.h"
#include "tun/TunnelEngine.h"
#include "tun/XrayTunnel.h"

// Thin orchestrator over the two tunnel engine implementations
// (SingBoxTunnel / Tun2ProxyTunnel in src/tun/): mode/engine state lives
// here, everything engine-specific was moved there verbatim. Platform
// work stays in the per-OS TunBackend (src/tun/*TunBackend).
TunManager::TunManager(ProcessManager *proc, const QString &supportDir, QObject *parent)
    : QObject(parent), m_proc(proc), m_supportDir(supportDir)
{
    // Fallback backend (DNS/interface queries only) until AppController
    // hands over ProcessManager's shared backend via setTunBackend().
    m_backend = createTunBackend(&m_fallbackState, supportDir, [](const QString &) {}, []() {});
    m_ownsBackend = true;
    m_backend->setLogFn([this](const QString &line) { emit logLine(line); });

    auto logFn = [this](const QString &line) { emit logLine(line); };
    auto errorFn = [this](const QString &message) { emit errorOccurred(message); };
    m_singBoxEngine = new SingBoxTunnel(m_proc, m_backend, m_supportDir, logFn, errorFn, this);
    m_tun2Engine = new Tun2ProxyTunnel(m_proc, m_backend, m_supportDir, logFn, errorFn, this);
    m_xrayEngine = new XrayTunnel(m_proc, m_backend, m_supportDir, logFn, errorFn, this);
}

TunManager::~TunManager()
{
    if (m_ownsBackend)
        delete m_backend;
}

void TunManager::setTunBackend(TunBackend *backend)
{
    if (!backend || backend == m_backend)
        return;
    if (m_ownsBackend)
        delete m_backend;
    m_ownsBackend = false;
    m_backend = backend;
    m_backend->setLogFn([this](const QString &line) { emit logLine(line); });
    m_singBoxEngine->setBackend(backend);
    m_tun2Engine->setBackend(backend);
    m_xrayEngine->setBackend(backend);
}

TunnelEngine *TunManager::activeEngine() const
{
    if (m_engine == QStringLiteral("tun2proxy"))
        return m_tun2Engine;
    if (m_engine == QStringLiteral("xray"))
        return m_xrayEngine;
    return m_singBoxEngine;
}

void TunManager::setMode(bool on)
{
    if (m_mode == on)
        return;
    m_mode = on;
    emit stateChanged();
}

void TunManager::setEngine(const QString &engine)
{
    QString normalized = (engine == QStringLiteral("singbox") || engine == QStringLiteral("xray"))
                               ? engine
                               : QStringLiteral("tun2proxy");
#if defined(Q_OS_WIN)
    // tun2proxy TUN is not implemented on Windows (the backend rejects
    // it); fall back to the sing-box pre-core instead of the default.
    if (normalized == QStringLiteral("tun2proxy"))
        normalized = QStringLiteral("singbox");
#endif
    if (m_engine == normalized)
        return;
    m_engine = normalized;
    emit stateChanged();
}

void TunManager::stopPreCore()
{
    activeEngine()->stop();
}

void TunManager::cleanupAfterStop()
{
    removeInterfaceDns();
    restoreLegacyDns(true);
    if (m_backend)
        m_backend->restoreSystemDnsSnapshot();
}

void TunManager::recoverOnStartup()
{
    if (!m_proc->tunRunning()) {
        restoreLegacyDns(false);
        removeInterfaceDns();
        if (m_backend)
            m_backend->restoreSystemDnsSnapshot();
    }
}

QString TunManager::defaultInterfaceName() const
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (!m_cachedDefaultIface.isEmpty() && now - m_defaultIfaceCacheMs < 60000)
        return m_cachedDefaultIface;
    const QString iface = m_backend ? m_backend->defaultInterfaceName() : QString();
    if (!iface.isEmpty()) {
        m_cachedDefaultIface = iface;
        m_defaultIfaceCacheMs = now;
    }
    return iface;
}

void TunManager::injectBind(QJsonObject &outbound, CoreEngine engine) const
{
    const QString iface = defaultInterfaceName();
    if (iface.isEmpty())
        return;
    if (engine == CoreEngine::SingBox) {
        outbound.insert(QStringLiteral("bind_interface"), iface);
    } else {
        QJsonObject ss = outbound.value(QStringLiteral("streamSettings")).toObject();
        QJsonObject sockopt = ss.value(QStringLiteral("sockopt")).toObject();
        sockopt.insert(QStringLiteral("interface"), iface);
        ss.insert(QStringLiteral("sockopt"), sockopt);
        outbound.insert(QStringLiteral("streamSettings"), ss);
    }
}

void TunManager::removeInterfaceDns()
{
    if (m_backend)
        m_backend->removeInterfaceDns();
}

void TunManager::restoreLegacyDns(bool allowElevatedFallback)
{
    if (m_backend)
        m_backend->restoreLegacyDns(allowElevatedFallback);
}

bool TunManager::startPreCore(bool psiphonActive)
{
    if (!m_mode)
        return true;
    if (m_proc->tunRunning())
        return true;
    if (!activeEngine()->start(psiphonActive))
        return false;
    // Tunnel is fully up (routes + DNS capture): reset flows established
    // before it so apps reconnect through the tunnel immediately instead
    // of holding direct connections until they expire.
    if (m_backend)
        m_backend->flushConnectionStates();
    return true;
}

void TunManager::applySelector(bool psiphonActive)
{
    activeEngine()->applySelector(psiphonActive);
}
