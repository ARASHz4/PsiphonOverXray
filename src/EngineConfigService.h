#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

class LibraryManager;
class ProcessManager;
class TunManager;
class TrafficMonitor;

// Builds the main engine config (writeCoreConfig) and the temporary
// ping-test engine config (buildPingEngineConfig): resolves the selected
// payload to an outbound, applies the TUN anti-loop bind when active, and
// writes the JSON file the engine binary is launched with.
// Extracted from AppController. User strings keep the "AppController"
// translation context via translate() so existing .ts entries still match.
class EngineConfigService : public QObject {
    Q_OBJECT

public:
    EngineConfigService(LibraryManager *library, ProcessManager *proc, TunManager *tun,
                        const QString &supportDir, QObject *parent = nullptr);

    void setTrafficMonitor(TrafficMonitor *traffic) { m_traffic = traffic; }

    // Main engine config for the currently selected config. With
    // validate=true (default) the written config is pre-flight checked
    // with the engine binary itself (xray run -test / sing-box check) and
    // a failure is reported via errorOccurred instead of letting the
    // engine die silently right after start. The watchdog passes false
    // so a persistently bad config does not re-dialog on every retry.
    bool writeCoreConfig(QString &binaryName, QStringList &args, bool validate = true);
    // Ping-test engine config (SOCKS on PingManager::kPort) for a flat row.
    bool buildPingEngineConfig(int row, int port, QString &binaryPath, QStringList &args);

signals:
    void logLine(const QString &line);
    void errorOccurred(const QString &message);
    void engineNameResolved(const QString &binaryName);

private:
    QString trText(const char *en) const;

    LibraryManager *m_library = nullptr;
    ProcessManager *m_proc = nullptr;
    TunManager *m_tun = nullptr;
    TrafficMonitor *m_traffic = nullptr;
    QString m_supportDir;
};
