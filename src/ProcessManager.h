#pragma once

#include <QObject>
#include <QString>

#include "tun/TunBackend.h"

class QProcess;
class QTimer;

// Windows: spawn helper console processes (engines, ping probes, reg.exe,
// powershell, ...) without a briefly flashing console window. No-op on
// other platforms.
void prepareHiddenConsoleProcess(QProcess *process);

// Owns the Xray and Psiphon child processes: start, restart, stop and log
// forwarding. Restarts are asynchronous (terminate now, start on the
// QProcess::finished signal, kill after 3s) so switching config/country
// while connected never blocks the UI thread in waitForFinished().
// All TUN pre-core launching/tracking is delegated to the per-platform
// TunBackend (src/tun/: Mac/Linux/Windows classes).
class ProcessManager : public QObject {
    Q_OBJECT

public:
    explicit ProcessManager(QObject *parent = nullptr);
    ~ProcessManager() override;

    bool xrayRunning() const;
    bool psiphonRunning() const;
    QString findBinary(const QString &name) const;

    bool startPsiphon(const QString &binaryPath, const QString &configPath, const QString &workDir);
    void restartPsiphon(const QString &binaryPath, const QString &configPath, const QString &workDir);
    bool startEngine(const QString &binaryPath, const QStringList &args);
    void restartEngine(const QString &binaryPath, const QStringList &args);
    void stopPsiphon();
    void stopAll();

    // TUN pre-core: an elevated (root) sing-box that owns the utun interface.
    // It is not our child process, so it is tracked by pid instead of QProcess.
    bool startTun(const QString &binaryPath, const QString &configPath, const QString &logPath, QString &error,
                  bool allowElevatedFallback = true);
    // One-time setup of a root-owned sing-box copy + narrow NOPASSWD sudoers
    // rule, after which TUN start/stop never prompt for a password again.
    // A version mismatch (or missing probe) rebuilds the helper in the same
    // single elevated prompt; *installAttempted reports whether that prompt
    // was shown this call so the caller never prompts a second time.
    bool ensureTunSudoers(const QString &bundledBinary, QString &error, bool *installAttempted = nullptr);
    // Deletes the root-owned helper copy (and its VERSION stamps) on clean
    // quit, so no standing NOPASSWD copy persists between runs. The next
    // TUN start recreates it via ensureTunSudoers (one elevated prompt).
    // Best-effort and silent: missing files or a legacy sudoers without
    // the rm rule just leave the copy for the next rebuild cycle.
    void removeInstalledHelper();
    bool startTun2Proxy(const QString &binaryPath, int socksPort, const QString &logPath, QString &error,
                        bool allowElevatedFallback = true);
    void stopTun();
    bool tunRunning() const;
    qint64 tunPid() const;
    // The platform TUN backend (owned); AppController hands it to TunManager.
    TunBackend *tunBackend() const { return m_tunBackend; }
    qint64 xrayPid() const;    // main engine pid (xray or sing-box), -1 when stopped
    bool engineIsXray() const; // main engine process was launched from the xray binary
    qint64 psiphonPid() const; // psiphon-tunnel-core pid, -1 when stopped
    void adoptTunPid(qint64 pid);

signals:
    void output(const QString &line);
    void stateChanged();
    void connectedRegion(const QString &code);
    // Engine exited within seconds of start (bad config, crash, bind
    // failure...): details carry the engine's last output lines so the
    // controller can show them in the error dialog instead of silently
    // flipping back to "disconnected".
    void engineStartupFailed(const QString &details);

private:
    void checkTunAlive();
    void handleProcessOutput(QProcess *p);

    QProcess *m_xray = nullptr;
    QProcess *m_psiphon = nullptr;
    TunLaunchState m_tunState;     // shared with the backend (proc/pid/timer)
    TunBackend *m_tunBackend = nullptr;

    // Pending async restarts (latest request wins while terminating).
    bool m_engineRestartPending = false;
    QString m_pendingEngineBinary;
    QStringList m_pendingEngineArgs;
    QTimer *m_engineKillTimer = nullptr;
    bool m_psiphonRestartPending = false;
    QString m_pendingPsiphonBinary;
    QString m_pendingPsiphonConfig;
    QString m_pendingPsiphonWorkDir;
    QTimer *m_psiphonKillTimer = nullptr;

    // Engine startup-failure surfacing (see engineStartupFailed).
    QStringList m_recentEngineLines;
    qint64 m_engineStartedMs = 0;
    qint64 m_lastStartupFailNotifyMs = 0;
    bool m_engineStopIntentional = false;
};
