#include "Tun2ProxyTunnel.h"

#include <QFile>

#include "ProcessManager.h"
#include "RegionCatalog.h"
#include "TunBackend.h"

bool Tun2ProxyTunnel::start(bool psiphonActive)
{
    const QString bin = m_proc->findBinary(QStringLiteral("tun2proxy"));
    if (bin.isEmpty()) {
        logLine(trTun("tun2proxy binary not found for TUN."));
        emitError(trTun("The tun2proxy binary is missing; install it (brew install tun2proxy) or place a tun2proxy binary in the app Resources folder and rebuild."));
        return false;
    }
    if (checkForeignConflict())
        return false;

    logLine(trTun("Starting tun2proxy — administrator approval required..."));
    QString sudoErr;
    bool helperPrompted = false;
    if (m_proc->ensureTunSudoers(bin, sudoErr, &helperPrompted))
        logLine(trTun("Password-less TUN helper is ready."));
    else
        logLine(trTun("TUN helper setup failed (%1); continuing with per-launch prompt.").arg(sudoErr));
    const int port = psiphonActive ? RegionCatalog::kPsiphonSocksPort
                                    : RegionCatalog::kXraySocksPort;
    QString err;
    if (!m_proc->startTun2Proxy(bin, port, m_supportDir + QStringLiteral("/tun-core.log"), err, !helperPrompted)) {
        logLine(trTun("tun2proxy failed to start: %1").arg(err));
        return false;
    }
    writePidFile();
    logLine(trTun("TUN mode on (tun2proxy)."));
    applyScopedDns();
    return true;
}

void Tun2ProxyTunnel::applyScopedDns()
{
    if (!m_backend)
        return;
    // Point-of-capture only: on macOS the backend adds host routes for the
    // currently configured DNS servers via the tunnel gateway (no DNS
    // setting is changed anywhere); on Linux/Windows it keeps the scoped
    // mechanism with the virtual-pool address.
    m_backend->setDnsServerAddress(QStringLiteral("198.18.0.1"));
    m_backend->applyInterfaceDns();
}

void Tun2ProxyTunnel::stop()
{
    m_proc->stopTun();
    QFile::remove(m_supportDir + QStringLiteral("/tun.pid"));
}
