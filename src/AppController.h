#pragma once

#include <QElapsedTimer>
#include <QIcon>
#include <QStringList>
#include <QSet>
#include <QQuickWindow>
#include <QSystemTrayIcon>
#include <QVariantList>
#include <QTranslator>

#include "AppSettings.h"
#include "Language.h"
#include "LinkConverter.h"
#include "RegionCatalog.h"
#include "Version.h"

class QAction;
class QNetworkReply;
class QPoint;
class QProcess;
class QTimer;
class QTcpSocket;
class QNetworkAccessManager;
class LibraryManager;
class PingManager;
class TunManager;
class QQmlEngine;
class QQuickWindow;

class ProcessManager;
class SubscriptionManager;

// QML controller: orchestration lives here; building blocks are
// AppSettings, SubscriptionManager, LinkConverter, XrayConfigBuilder,
// SingBoxConfigBuilder, PsiphonConfigBuilder, PingManager,
// ProcessManager and SystemProxy. (The legacy widget UI was removed;
// selection state is held in plain members, not hidden widgets.)
class AppController : public QObject {
    Q_OBJECT

public:
    explicit AppController(QObject *parent = nullptr);
    ~AppController() override;

    // --- QML-facing API (used by qml/main.qml as `appController`) ---
    Q_PROPERTY(bool xrayRunning READ isXrayRunning NOTIFY uiStateChanged)
    Q_PROPERTY(bool psiphonRunning READ isPsiphonRunning NOTIFY uiStateChanged)
    Q_PROPERTY(bool running READ isRunning NOTIFY uiStateChanged)
    Q_PROPERTY(bool proxyApplied READ isProxyApplied NOTIFY uiStateChanged)
    Q_PROPERTY(int appliedProxyPort READ appliedProxyPort NOTIFY uiStateChanged)
    Q_PROPERTY(bool usePsiphon READ usePsiphon WRITE setUsePsiphon NOTIFY uiStateChanged)
    Q_PROPERTY(bool tunMode READ tunMode WRITE setTunMode NOTIFY uiStateChanged)
    Q_PROPERTY(bool systemProxyMode READ systemProxyMode WRITE setSystemProxyMode NOTIFY uiStateChanged)
    Q_PROPERTY(bool tunRunning READ tunRunning NOTIFY uiStateChanged)
    Q_PROPERTY(bool psiphonConnecting READ psiphonConnecting NOTIFY uiStateChanged)
    Q_PROPERTY(QString themeMode READ themeMode WRITE setThemeMode NOTIFY uiStateChanged)
    Q_PROPERTY(QString tunEngine READ tunEngine WRITE setTunEngine NOTIFY uiStateChanged)
    Q_PROPERTY(int activeRegionIndex READ activePsiphonRegion NOTIFY uiStateChanged)
    Q_PROPERTY(QString activeRegionCode READ activeRegionCode NOTIFY uiStateChanged)
    Q_PROPERTY(int selectedRegionIndex READ currentRegionRow NOTIFY uiStateChanged)
    Q_PROPERTY(QString engineName READ engineNameText NOTIFY uiStateChanged)
    Q_PROPERTY(QString language READ languageCode NOTIFY uiStateChanged)
    Q_PROPERTY(QString version READ appVersion CONSTANT)
    Q_PROPERTY(QString logText READ logText NOTIFY logChanged)
    Q_PROPERTY(QVariantList configRows READ configRows NOTIFY uiStateChanged)
    Q_PROPERTY(QVariantList regions READ regionRows NOTIFY uiStateChanged)
    Q_PROPERTY(bool quitting READ isQuitting NOTIFY uiStateChanged)
    Q_PROPERTY(qint64 downloadTotalBytes READ downloadTotalBytes NOTIFY trafficChanged)
    Q_PROPERTY(qint64 uploadTotalBytes READ uploadTotalBytes NOTIFY trafficChanged)
    Q_PROPERTY(double downloadRate READ downloadRate NOTIFY trafficChanged)
    Q_PROPERTY(double uploadRate READ uploadRate NOTIFY trafficChanged)

    bool isXrayRunning() const;
    bool isPsiphonRunning() const;
    bool isRunning() const { return isXrayRunning() || isPsiphonRunning(); }
    bool isProxyApplied() const { return m_proxyApplied; }
    int appliedProxyPort() const { return m_appliedProxyPort; }
    bool usePsiphon() const { return m_usePsiphon; }
    Q_INVOKABLE void setUsePsiphon(bool on);
    bool tunMode() const;
    bool systemProxyMode() const { return m_useSystemProxy; }
    bool tunRunning() const;
    bool psiphonConnecting() const { return m_psiphonConnecting; }
    Q_INVOKABLE void setTunMode(bool on);
    Q_INVOKABLE void setSystemProxyMode(bool on);
    QString themeMode() const { return m_themeMode; }
    Q_INVOKABLE void setThemeMode(const QString &mode);
    QString tunEngine() const;
    Q_INVOKABLE void setTunEngine(const QString &engine);
    int activePsiphonRegion() const { return m_activePsiphonRegion; }
    QString activeRegionCode() const
    {
        if (m_activePsiphonRegion >= 0)
            return RegionCatalog::codeAt(m_activePsiphonRegion);
        // While connecting, the target region is the selected row.
        return (m_psiphonConnecting && currentRegionRow() >= 0)
                   ? RegionCatalog::codeAt(currentRegionRow())
                   : QString();
    }
    int currentRegionRow() const;
    QString engineNameText() const { return m_engineName.isEmpty() ? QStringLiteral("Xray") : m_engineName; }
    QString languageCode() const { return languageToString(m_lang); }
    QString appVersion() const { return QStringLiteral(APP_VERSION); }
    QString logText() const { return m_logText; }
    QVariantList configRows() const;
    QVariantList regionRows() const;
    bool isQuitting() const { return m_quitting; }
    qint64 downloadTotalBytes() const { return static_cast<qint64>(m_downTotal); }
    qint64 uploadTotalBytes() const { return static_cast<qint64>(m_upTotal); }
    double downloadRate() const { return m_downRate; }
    double uploadRate() const { return m_upRate; }
    void setQmlWindow(QQuickWindow *window) { m_qmlWindow = window; }
    bool restoreWindowState(QQuickWindow *window); // returns saved maximized flag
    void setQmlEngine(QQmlEngine *engine) { m_qmlEngine = engine; }

    Q_INVOKABLE void fetchSubscriptionUrl(const QString &url);
    Q_INVOKABLE bool addSingleConfigText(const QString &text);
    Q_INVOKABLE void selectConfig(int flatIndex);
    Q_INVOKABLE void pingConfig(int flatIndex);
    Q_INVOKABLE void pingSelected();
    Q_INVOKABLE void pingAllConfigs();
    Q_INVOKABLE void deleteConfig(int flatIndex);
    Q_INVOKABLE void deleteSubscriptionEntry(int entryIndex);
    Q_INVOKABLE void toggleGroup(int entryIndex);
    Q_INVOKABLE void updateSubscriptionEntry(int entryIndex);
    Q_INVOKABLE void toggleConnect();
    Q_INVOKABLE void selectRegion(int index);
    Q_INVOKABLE void pingRegion(int index);
    Q_INVOKABLE void setLanguageByCode(const QString &code);
    Q_INVOKABLE void quitCompletely();
    Q_INVOKABLE void clearLog();

signals:
    void uiStateChanged();
    void logChanged();
    void trafficChanged();
    void errorOccurred(const QString &message);

protected:

private slots:
    void dockReopen();
    void onRegionChanged(int index);
    void onPsiphonSwitchChanged(bool on);
    void onLinksReady(const QStringList &links);
    void onFetchFailed(const QString &message);
    void onConnectedRegion(const QString &code);
    void onRegionPingFinished(QNetworkReply *reply);
    void onConfigChanged();
    void startAll();
    void stopAll();
    void toggleConnection();
    void trayActivated(QSystemTrayIcon::ActivationReason reason);
    void quitApp();

private:
    // English source strings only in code; Persian lives in the .ts file.
    QString trText(const char *en) const
    {
        return tr(en);
    }
    QString supportDir() const;
    QString regionDir(int regionIndex) const;
    int currentProxyPort() const;
    int selectedFlatIndex() const;
    void startSubscriptionFetch(const QString &url);
    void pingAll();
    bool buildPingEngineConfig(int row, QString &binaryPath, QStringList &args);
    void onPingRowStarted(int row);
    void onPingRowFinished(int row, bool ok, bool timedOut, qint64 ms);
    void markConfigPingResult(int row, const QString &result, bool timedOut, bool ok, qint64 ms);
    void setConfigPingText(int row, const QString &text, const QColor &color);
    bool startPsiphonForRegion(int index);
    void pingRegionRow(int row);
    void deleteConfigAtFlat(int flat);
    void deleteSubscriptionGroup(int entryIndex);
    bool writeCoreConfig(QString &binaryName, QStringList &args);
    void applyTunSelector(bool restartTun2Proxy = false);
    bool writePsiphonConfigFile(int regionIndex, const QString &path);
    void appendLog(const QString &text);
    void updateStatus();
    void saveAllSettings();
    void applyProxy(bool enable);
    void beginSession();
    void endSession();
    void restartDroppedParts();
    void sampleTraffic();
    void startNettopSample();
    void parseTrafficSample();
    void applyLanguage();
    void setLanguage(AppLanguage lang);
    void shutdownCleanly();
    void saveWindowState();
    void showQmlWindow();
    QIcon makeTrayIcon(bool connected, bool psiphon) const;
    void refreshTray();
    QString displayNameForEntry(const QString &payload) const;
    static QString displayNameForLink(const QString &link);


    AppSettings m_settings;
    AppLanguage m_lang = AppLanguage::Fa;
    SubscriptionManager *m_subMgr = nullptr;
    ProcessManager *m_proc = nullptr;
    QTranslator *m_translator = nullptr;

    int m_regionRow = -1;
    QString m_pendingSubUrl;
    QString m_lastSubscriptionUrl;


    QSystemTrayIcon *m_tray = nullptr;
    QQuickWindow *m_qmlWindow = nullptr;
    QString m_logText;
    QString m_lastUiStateKey;
    QStringList m_regionPingTexts;
    QStringList m_regionPingColors;
    QAction *m_showAction = nullptr;
    QAction *m_quitAction = nullptr;
    QAction *m_connectAction = nullptr;
    QAction *m_psiphonAction = nullptr;
    bool m_quitting = false;
    bool m_proxyApplied = false;
    bool m_usePsiphon = true;
    bool m_useSystemProxy = true;
    TunManager *m_tun = nullptr;
    bool m_tunTransition = false; // reentrancy guard while elevated TUN start/stop waits pump events
    QString m_themeMode = QStringLiteral("system");
    QQmlEngine *m_qmlEngine = nullptr;
    QTimer *m_windowSaveTimer = nullptr;
    int m_autoPingedRegion = -1;
    QString m_engineName;
    int m_appliedProxyPort = -1;
    bool m_trayHintShown = false;
    bool m_suppressConfigRestart = false;
    int m_pendingUpdateEntry = -1;

    PingManager *m_pinger = nullptr;
    LibraryManager *m_library = nullptr;

    // Live session traffic stats (hero card): nettop per-process counters
    // for the engine + psiphon pids, delta-accumulated per session.
    QProcess *m_trafficProc = nullptr;
    QTimer *m_trafficTimer = nullptr;
    bool m_sessionActive = false;
    qint64 m_sessionStartMs = 0;
    qint64 m_lastSampleMs = 0;
    quint64 m_downTotal = 0;
    quint64 m_upTotal = 0;
    double m_downRate = 0.0;
    double m_upRate = 0.0;
    QSet<qint64> m_samplePids;
    QHash<qint64, QPair<quint64, quint64>> m_lastProcBytes;
    bool m_sampleFromXray = false; // last sample came from the Xray StatsService API
    bool m_samplePrimed = false;   // first sample of a session only sets baselines
    bool m_wantConnected = false;  // user asked for a live session (watchdog restarts dropped parts)
    bool m_psiphonConnecting = false; // psiphon process up, tunnel notice not yet received
    bool m_wantPsiphon = false;
    bool m_watchdogCooling = false;
    int m_watchdogMisses = 0;
    quint64 m_lastXrayDown = 0;
    quint64 m_lastXrayUp = 0;

    int m_activePsiphonRegion = -1;
    bool m_suppressRegionRestart = false;
    bool m_regionPingInProgress = false;
    int m_regionPingTarget = -1;
    int m_regionPingRestore = -1;
    QElapsedTimer m_regionPingTimer;
    QNetworkAccessManager *m_net = nullptr;
};
