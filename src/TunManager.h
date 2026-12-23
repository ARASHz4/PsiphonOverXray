#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>

#include "LinkConverter.h"
#include "tun/TunBackend.h"

class ProcessManager;
class SingBoxTunnel;
class Tun2ProxyTunnel;
class XrayTunnel;
class TunnelEngine;

// Owns TUN mode/engine state and delegates the elevated pre-core
// lifecycle to the active tunnel engine implementation
// (SingBoxTunnel / Tun2ProxyTunnel in src/tun/), which in turn uses
// ProcessManager plus the per-platform TunBackend for launches.
// Also owns the outbound interface binding used for loop protection.
// Connection orchestration stays in AppController, which drives this
// manager.
class TunManager : public QObject {
    Q_OBJECT

public:
    TunManager(ProcessManager *proc, const QString &supportDir, QObject *parent = nullptr);
    ~TunManager() override;

    // Use ProcessManager's backend instance (single shared backend).
    // Without this call a fallback backend with a dummy launch state is
    // created for the DNS/interface queries only.
    void setTunBackend(TunBackend *backend);

    bool mode() const { return m_mode; }
    void setMode(bool on);
    QString engine() const { return m_engine; }
    void setEngine(const QString &engine);

    bool startPreCore(bool psiphonActive);
    void stopPreCore();
    void cleanupAfterStop();
    void recoverOnStartup();
    void applySelector(bool psiphonActive);
    void injectBind(QJsonObject &outbound, CoreEngine engine) const;
    QString defaultInterfaceName() const;

signals:
    void logLine(const QString &line);
    void errorOccurred(const QString &message);
    void stateChanged();

private:
    TunnelEngine *activeEngine() const;
    void applyInterfaceDns();
    void removeInterfaceDns();
    void restoreLegacyDns(bool allowElevatedFallback);

    ProcessManager *m_proc = nullptr;
    QString m_supportDir;
    bool m_mode = false;
    QString m_engine = QStringLiteral("singbox"); // singbox | tun2proxy
    TunBackend *m_backend = nullptr;
    bool m_ownsBackend = false;
    SingBoxTunnel *m_singBoxEngine = nullptr;
    Tun2ProxyTunnel *m_tun2Engine = nullptr;
    XrayTunnel *m_xrayEngine = nullptr;
    TunLaunchState m_fallbackState; // dummy state for the fallback backend
    // Default-interface lookup runs external tools (networksetup/route/ip/
    // PowerShell) and can take seconds; cache successes for 60s so live
    // config/country switches never block the UI thread on it repeatedly.
    mutable QString m_cachedDefaultIface;
    mutable qint64 m_defaultIfaceCacheMs = 0;
};
