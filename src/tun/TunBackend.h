#pragma once

#include <QString>
#include <QStringList>
#include <functional>

class QProcess;
class QTimer;

// Mutable launch state shared with the platform backend. Owned by
// ProcessManager (it owns the QProcess and its output forwarding); the
// backend only reads/writes these fields while launching/stopping TUN.
struct TunLaunchState {
    QProcess *proc = nullptr; // elevated pre-core launcher process (or tun2proxy)
    qint64 pid = -1;          // launcher pid (sudo/pkexec) or daemon/elevated pid
    qint64 childPid = -1;     // sing-box pid under sudo (macOS password-less path)
    QString corePidPath;      // daemonizer pidfile (macOS fallback path)
    QTimer *timer = nullptr;  // liveness poll timer (owned by ProcessManager)
};

// One tunnel backend per operating system (MacTunBackend,
// LinuxTunBackend, WindowsTunBackend). All platform-specific TUN code —
// elevated launch, pid tracking, per-interface DNS, default-interface
// detection, foreign-TUN check — lives in the backend for the build
// platform; ProcessManager (launch lifecycle) and TunManager (DNS/bind)
// delegate here. The code inside each backend is the exact code that used
// to live in #if branches of ProcessManager/TunManager.
class TunBackend {
public:
    TunBackend(TunLaunchState *state, const QString &supportDir,
               std::function<void(const QString &)> outputFn,
               std::function<void()> stateChangedFn);
    virtual ~TunBackend() = default;

    void setSupportDir(const QString &dir) { m_supportDir = dir; }
    const QString &supportDir() const { return m_supportDir; }
    // TunManager-context log sink (per-interface DNS / legacy restore logs).
    void setLogFn(std::function<void(const QString &)> fn) { m_logFn = std::move(fn); }
    // Per-interface DNS server address to point the OS resolver at. This
    // is engine-dependent and set by TunManager before applyInterfaceDns():
    // sing-box pre-core hijack address 172.28.0.2, or tun2proxy virtual-DNS
    // pool address 198.18.0.1 (tun2proxy only answers DNS queries whose
    // destination is inside its virtual pool 198.18.0.0/15).
    void setDnsServerAddress(const QString &addr)
    {
        if (!addr.isEmpty())
            m_dnsServer = addr;
    }

    virtual bool startTun(const QString &binaryPath, const QString &configPath, const QString &logPath,
                          QString &error, bool allowElevatedFallback) = 0;
    virtual bool startTun2Proxy(const QString &binaryPath, int socksPort, const QString &logPath,
                                QString &error, bool allowElevatedFallback) = 0;
    virtual void stopTun() = 0;
    virtual bool tunRunning() const = 0;
    virtual void checkAlive() = 0;
    virtual void adoptTunPid(qint64 pid) = 0;
    virtual bool ensureTunSudoers(const QString &bundledBinary, QString &error, bool *installAttempted) = 0;
    virtual void removeInstalledHelper() = 0;

    virtual QString defaultInterfaceName() const = 0;
    virtual void applyInterfaceDns() = 0;
    virtual void removeInterfaceDns() = 0;
    virtual void restoreLegacyDns(bool allowElevatedFallback) = 0;
    // Restores a pre-tunnel service-DNS snapshot left by older builds
    // (cleaned up on stop/startup-recovery). No-op elsewhere / when absent.
    virtual void restoreSystemDnsSnapshot() {}
    // App-managed default route via the tunnel gateway (macOS: installed
    // for tun2proxy, and for sing-box as a guarantee on top of its
    // auto_route which may not capture traffic on some macOS versions).
    virtual bool setupDefaultRoutes(QString &error)
    {
        Q_UNUSED(error);
        return true;
    }
    virtual bool removeDefaultRoutes() { return true; }
    // Reset pre-existing connections system-wide after the tunnel is up
    // (macOS: pfctl state flush + resolver cache flush), so apps drop
    // direct connections established before the tunnel instead of
    // holding them until they time out. No-op on other platforms.
    virtual void flushConnectionStates() {}
    // Engine-level DNS capture (default: the platform mechanism in
    // applyInterfaceDns). macOS additionally sets scoped per-interface
    // DNS for sing-box/Xray so the resolver prefers tunnel DNS over any
    // link-local/RA IPv6 servers that cannot be routed into the tunnel.
    virtual void applyScopedDns() { applyInterfaceDns(); }
    // Name of a foreign utun/tun owning the default route, or empty.
    virtual QString foreignTunInterface() const = 0;

protected:
    // Keeps the "TunManager" translation context of the moved DNS code.
    QString trTun(const char *en) const;
    void emitOutput(const QString &line);
    void emitStateChanged();
    void logLineTun(const QString &line);
    void clearTun();

    TunLaunchState *m_state = nullptr;
    QString m_supportDir;
    std::function<void(const QString &)> m_outputFn;
    std::function<void()> m_stateChangedFn;
    std::function<void(const QString &)> m_logFn;
    bool m_dnsApplied = false; // this session set the per-interface DNS
    QString m_dnsServer = QStringLiteral("172.28.0.2");
};

// Creates the backend for the current platform.
TunBackend *createTunBackend(TunLaunchState *state, const QString &supportDir,
                             std::function<void(const QString &)> outputFn,
                             std::function<void()> stateChangedFn);
