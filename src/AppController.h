#pragma once

#include <QMap>
#include <QObject>
#include <QStringList>
#include <QSystemTrayIcon>
#include <QTranslator>
#include <QVariantList>

#include "AppSettings.h"
#include "Language.h"
#include "RegionCatalog.h"
#include "Version.h"

class QProcess;
class QTimer;
class QQuickWindow;
class QQmlEngine;
class QSystemTrayIcon;

class EngineConfigService;
class LibraryManager;
class LogBuffer;
class PingManager;
class ProcessManager;
class PsiphonManager;
class SubscriptionManager;
class TrayManager;
class TrafficMonitor;
class TunManager;
class WindowStateManager;

// QML controller (facade): owns orchestration that spans several managers
// (Connect/Disconnect, TUN live-switch + rollback, system proxy, watchdog,
// library mutations) and exposes the QML-facing API. Self-contained pieces
// live in dedicated classes: LibraryManager (library state),
// PsiphonManager (tunnel + country ping), EngineConfigService (engine/ping
// config files), TunManager (TUN pre-core/DNS on top of ProcessManager),
// PingManager (real-delay config ping), TrafficMonitor (session stats),
// TrayManager (tray icon/menu), WindowStateManager (window geometry),
// DockReopen (macOS Dock click) and LogBuffer (log text).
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
    Q_PROPERTY(QString xrayVersion READ xrayVersion NOTIFY toolVersionsChanged)
    Q_PROPERTY(QString singBoxVersion READ singBoxVersion NOTIFY toolVersionsChanged)
    Q_PROPERTY(QString tun2ProxyVersion READ tun2ProxyVersion NOTIFY toolVersionsChanged)
    Q_PROPERTY(QString psiphonVersion READ psiphonVersion NOTIFY toolVersionsChanged)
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
    bool usePsiphon() const;
    Q_INVOKABLE void setUsePsiphon(bool on);
    bool tunMode() const;
    bool systemProxyMode() const { return m_useSystemProxy; }
    bool tunRunning() const;
    bool psiphonConnecting() const;
    Q_INVOKABLE void setTunMode(bool on);
    Q_INVOKABLE void setSystemProxyMode(bool on);
    QString themeMode() const { return m_themeMode; }
    Q_INVOKABLE void setThemeMode(const QString &mode);
    QString tunEngine() const;
    Q_INVOKABLE void setTunEngine(const QString &engine);
    int activePsiphonRegion() const;
    QString activeRegionCode() const;
    int currentRegionRow() const;
    QString engineNameText() const { return m_engineName.isEmpty() ? QStringLiteral("Xray") : m_engineName; }
    QString languageCode() const { return languageToString(m_lang); }
    QString appVersion() const { return QStringLiteral(APP_VERSION); }
    QString xrayVersion() const { return m_xrayVersion; }
    QString singBoxVersion() const { return m_singBoxVersion; }
    QString tun2ProxyVersion() const { return m_tun2ProxyVersion; }
    QString psiphonVersion() const { return m_psiphonVersion; }
    // (Re)query the bundled helper binaries' version strings asynchronously
    // (`xray version`, `sing-box version`, `tun2proxy --version`); results
    // land in the *Version properties above. Called by the About page.
    Q_INVOKABLE void refreshToolVersions();
    QString logText() const;
    QVariantList configRows() const;
    QVariantList regionRows() const;
    bool isQuitting() const { return m_quitting; }
    qint64 downloadTotalBytes() const;
    qint64 uploadTotalBytes() const;
    double downloadRate() const;
    double uploadRate() const;
    void setQmlWindow(QQuickWindow *window) { m_qmlWindow = window; }
    bool restoreWindowState(QQuickWindow *window); // returns saved maximized flag
    void setQmlEngine(QQmlEngine *engine) { m_qmlEngine = engine; }

    Q_INVOKABLE void fetchSubscriptionUrl(const QString &url);
    // Parses every config found in free-form text (share URIs and/or JSON
    // config objects, ignoring surrounding prose) and adds each as its own
    // library entry. Returns true when at least one was added.
    Q_INVOKABLE bool addConfigsFromText(const QString &text);
    Q_INVOKABLE void selectConfig(int flatIndex);
    Q_INVOKABLE void pingConfig(int flatIndex);
    Q_INVOKABLE void pingSelected();
    Q_INVOKABLE void pingAllConfigs();
    Q_INVOKABLE void deleteConfig(int flatIndex);
    Q_INVOKABLE void pingSubscriptionEntry(int entryIndex);
    Q_INVOKABLE void deleteSubscriptionEntry(int entryIndex);
    Q_INVOKABLE void toggleGroup(int entryIndex);
    Q_INVOKABLE void updateSubscriptionEntry(int entryIndex);
    Q_INVOKABLE void toggleConnect();
    Q_INVOKABLE void selectRegion(int index);
    Q_INVOKABLE void pingRegion(int index);
    Q_INVOKABLE void setLanguageByCode(const QString &code);
    Q_INVOKABLE QString formatBytes(qint64 bytes) const;
    Q_INVOKABLE QString formatDuration(qint64 seconds) const;
    Q_INVOKABLE void quitCompletely();
    Q_INVOKABLE void clearLog();
    // Current clipboard text (for the dialogs' Paste buttons).
    Q_INVOKABLE QString clipboardText() const;

signals:
    void uiStateChanged();
    void logChanged();
    void trafficChanged();
    void toolVersionsChanged();
    void errorOccurred(const QString &message);

public slots:
    void dockReopen();

private slots:
    void onLinksReady(const QStringList &links);
    void onFetchFailed(const QString &message);
    void onConfigChanged();
    void trayActivated(QSystemTrayIcon::ActivationReason reason);

private:
    // English source strings only in code; Persian lives in the .ts file.
    QString trText(const char *en) const { return tr(en); }
    QString supportDir() const;
    int currentProxyPort() const;
    int selectedFlatIndex() const;
    void startSubscriptionFetch(const QString &url);
    void pingAll();
    void appendLog(const QString &text);
    void updateStatus();
    void saveAllSettings();
    void applyProxy(bool enable);
    void applyTunSelector(bool restartTun2Proxy = false);
    void beginSession();
    void endSession();
    void restartDroppedParts();
    void applyLanguage();
    void setLanguage(AppLanguage lang);
    void shutdownCleanly();
    void showQmlWindow();
    void refreshTray();
    void startAll();
    void stopAll();
    void queryToolVersion(const QString &binName, const QStringList &args, QString &dest);
    void queryPsiphonVersion();
    void toggleConnection();
    void quitApp();
    void deleteConfigAtFlat(int flat);
    void deleteSubscriptionGroup(int entryIndex);
    QString displayNameForEntry(const QString &payload) const;
    static QString displayNameForLink(const QString &link);
    void onPingRowStarted(int row);
    void onPingRowFinished(int row, bool ok, bool timedOut, qint64 ms);
    void setConfigPingText(int row, const QString &text);

    AppSettings m_settings;
    AppLanguage m_lang = AppLanguage::Fa;
    SubscriptionManager *m_subMgr = nullptr;
    ProcessManager *m_proc = nullptr;
    QTranslator *m_translator = nullptr;

    QString m_pendingSubUrl;
    QString m_lastSubscriptionUrl;
    int m_pendingUpdateEntry = -1;

    TrayManager *m_tray = nullptr;
    WindowStateManager *m_windowState = nullptr;
    QQuickWindow *m_qmlWindow = nullptr;
    LogBuffer *m_log = nullptr;
    EngineConfigService *m_engineCfg = nullptr;
    PsiphonManager *m_psiphonMgr = nullptr;
    QQmlEngine *m_qmlEngine = nullptr;

    bool m_quitting = false;
    bool m_proxyApplied = false;
    int m_appliedProxyPort = -1;
    // Session-only switch: always off on a fresh launch, never persisted.
    bool m_useSystemProxy = false;
    TunManager *m_tun = nullptr;
    bool m_tunTransition = false; // reentrancy guard while elevated TUN start/stop waits pump events
    QString m_themeMode = QStringLiteral("system");
    QString m_lastUiStateKey;
    QString m_engineName;
    bool m_suppressConfigRestart = false;

    PingManager *m_pinger = nullptr;
    LibraryManager *m_library = nullptr;
    // Payload captured when a config ping starts, keyed by row: if the
    // library changes while the ping runs, the result still lands on the
    // config that was actually pinged (results are payload-keyed).
    QMap<int, QString> m_pingPayloadByRow;
    TrafficMonitor *m_traffic = nullptr;
    // Bundled helper version strings for the About page (filled async by
    // refreshToolVersions; empty = not queried yet, localized fallback text
    // once a query ran and failed).
    QString m_xrayVersion;
    QString m_singBoxVersion;
    QString m_tun2ProxyVersion;
    QString m_psiphonVersion;
    bool m_wantConnected = false;  // user asked for a live session (watchdog restarts dropped parts)
    bool m_watchdogCooling = false;
    int m_watchdogMisses = 0;
};
