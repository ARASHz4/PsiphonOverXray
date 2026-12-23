#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>

#include "LinkConverter.h"

class ProcessManager;

// Owns everything TUN: mode/engine state, the elevated pre-core lifecycle
// (sing-box selector core or tun2proxy), per-interface DNS on the utun,
// legacy Wi-Fi DNS restore, and the outbound interface binding used for
// loop protection. Connection orchestration stays in AppController,
// which drives this manager.
class TunManager : public QObject {
    Q_OBJECT

public:
    TunManager(ProcessManager *proc, const QString &supportDir, QObject *parent = nullptr);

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
    QString tunDnsServiceName() const;
    QString tunDnsBackupPath() const;
    void applyInterfaceDns();
    void removeInterfaceDns();
    void restoreLegacyDns(bool allowElevatedFallback);

    ProcessManager *m_proc = nullptr;
    QString m_supportDir;
    bool m_mode = false;
    QString m_engine = QStringLiteral("singbox"); // singbox | tun2proxy
    // Linux/Windows only: whether this session set the per-interface DNS,
    // so cleanup does not prompt for elevation when nothing was changed.
    // (macOS scutil cleanup is password-less and stays unconditional.)
    bool m_interfaceDnsApplied = false;
};
