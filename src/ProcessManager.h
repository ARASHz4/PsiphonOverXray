#pragma once

#include <QObject>
#include <QString>

class QProcess;
class QTimer;

// Owns the Xray and Psiphon child processes: start, restart, stop and log forwarding.
class ProcessManager : public QObject {
    Q_OBJECT

public:
    explicit ProcessManager(QObject *parent = nullptr);

    bool xrayRunning() const;
    bool psiphonRunning() const;
    QString findBinary(const QString &name) const;

    bool startXray(const QString &binaryPath, const QString &configPath);
    bool startPsiphon(const QString &binaryPath, const QString &configPath, const QString &workDir);
    void restartPsiphon(const QString &binaryPath, const QString &configPath, const QString &workDir);
    bool startEngine(const QString &binaryPath, const QStringList &args);
    void restartEngine(const QString &binaryPath, const QStringList &args);
    void restartXray(const QString &binaryPath, const QString &configPath);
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
    bool ensurePamTid(QString &error);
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
    qint64 tunPid() const { return m_tunChildPid > 0 ? m_tunChildPid : m_tunPid; }
    qint64 xrayPid() const;    // main engine pid (xray or sing-box), -1 when stopped
    bool engineIsXray() const; // main engine process was launched from the xray binary
    qint64 psiphonPid() const; // psiphon-tunnel-core pid, -1 when stopped
    void adoptTunPid(qint64 pid);

signals:
    void output(const QString &line);
    void stateChanged();
    void connectedRegion(const QString &code);

private:
    void checkTunAlive();
    void clearTun();

    QProcess *m_xray = nullptr;
    QProcess *m_psiphon = nullptr;
    QProcess *m_tunProc = nullptr; // sudo-owned TUN core (password-less path)
    qint64 m_tunPid = -1;          // sudo pid (sudo path) or daemon pid
    qint64 m_tunChildPid = -1;     // sing-box pid under sudo
    QString m_tunCorePidPath;      // daemonizer pidfile (fallback path), cleaned on stop
    QTimer *m_tunTimer = nullptr;
};
