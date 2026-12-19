#pragma once

#include <QObject>
#include <QString>

class QProcess;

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

signals:
    void output(const QString &line);
    void stateChanged();
    void connectedRegion(const QString &code);

private:
    QProcess *m_xray = nullptr;
    QProcess *m_psiphon = nullptr;
};
