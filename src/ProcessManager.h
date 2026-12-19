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
    bool startTun(const QString &binaryPath, const QString &configPath, const QString &logPath, QString &error);
    void stopTun();
    bool tunRunning() const;
    qint64 tunPid() const { return m_tunPid; }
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
    qint64 m_tunPid = -1;
    QTimer *m_tunTimer = nullptr;
};
