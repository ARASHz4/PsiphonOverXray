#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;
class ProcessManager;

// Owns everything Psiphon-tunnel related: the selected/active egress
// country, start/restart of the tunnel for a region, the onPsiphon switch
// effect, the CONNECTED auto-ping, and the per-country ping test
// (real request through SOCKS 1081 via a dedicated QNetworkAccessManager).
// Extracted from AppController; engine/TUN/proxy orchestration stays in
// AppController and is reached through the injected providers/signals.
// User strings keep the "AppController" translation context.
class PsiphonManager : public QObject {
    Q_OBJECT

public:
    PsiphonManager(ProcessManager *proc, const QString &supportDir, QObject *parent = nullptr);
    ~PsiphonManager() override;

    // Injected AppController state (proxy applied or not, TUN selector).
    void setProxyAppliedProvider(std::function<bool()> fn) { m_proxyAppliedFn = std::move(fn); }
    void setAppliedProxyPortProvider(std::function<int()> fn) { m_appliedProxyPortFn = std::move(fn); }
    void setTunSelectorFn(std::function<void(bool)> fn) { m_tunSelectorFn = std::move(fn); }

    int regionRow() const { return m_regionRow; }
    void setRegionRow(int row) { m_regionRow = row; }
    int activeRegion() const { return m_activeRegion; }
    bool connecting() const { return m_connecting; }
    void setConnecting(bool on) { m_connecting = on; }
    bool usePsiphon() const { return m_usePsiphon; }
    bool wantPsiphon() const { return m_wantPsiphon; }
    bool regionPingInProgress() const { return m_regionPingInProgress; }
    QString pingText(int i) const { return i < m_regionPingTexts.size() ? m_regionPingTexts.at(i) : QString(); }
    QString pingColor(int i) const
    {
        return i < m_regionPingColors.size() && !m_regionPingColors.at(i).isEmpty()
                   ? m_regionPingColors.at(i)
                   : QStringLiteral("#9ca3af");
    }
    QString activeRegionCode() const;

    // Persist + (when the engine is running) (re)start the tunnel.
    void onRegionChanged(int index);
    // QML entry: guarded against handshake-in-progress spam.
    void selectRegion(int index);
    bool startForRegion(int index);
    // Switch effect (formerly AppController::onPsiphonSwitchChanged).
    void setUsePsiphon(bool on);
    void pingRegionRow(int row);
    void onConnectedRegion(const QString &code);
    // Called from AppController::updateStatus: mirror process reality.
    void syncProcessState();
    // Disconnect: forget connecting/active country.
    void resetSessionState();

signals:
    void logLine(const QString &line);
    void stateChanged();
    void proxyRefreshRequested(); // AppController reapplies the system proxy port
    void regionPersistRequested(int index);

private slots:
    void onRegionPingFinished(QNetworkReply *reply);

private:
    QString trText(const char *en) const;
    QString regionDir(int regionIndex) const;
    bool writeConfigFile(int regionIndex, const QString &path);
    void applyTunSelector(bool restartTun2Proxy);

    ProcessManager *m_proc = nullptr;
    QString m_supportDir;

    std::function<bool()> m_proxyAppliedFn;
    std::function<int()> m_appliedProxyPortFn;
    std::function<void(bool)> m_tunSelectorFn;

    int m_regionRow = -1;
    int m_activeRegion = -1;
    bool m_connecting = false; // process up, ConnectedServerRegion not yet seen
    bool m_usePsiphon = false; // session-only switch (never persisted)
    bool m_wantPsiphon = false;
    int m_autoPingedRegion = -1;

    QNetworkAccessManager *m_net = nullptr;
    QStringList m_regionPingTexts;
    QStringList m_regionPingColors;
    bool m_regionPingInProgress = false;
    int m_regionPingTarget = -1;
    int m_regionPingRestore = -1;
    QElapsedTimer m_regionPingTimer;
};
