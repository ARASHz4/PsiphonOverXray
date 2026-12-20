#pragma once

#include <QElapsedTimer>
#include <QIcon>
#include <QMainWindow>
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
class QTcpSocket;
class QNetworkAccessManager;
class PingManager;
class QQmlEngine;
class QQuickWindow;

class ProcessManager;
class SubscriptionManager;

// QML controller: orchestration lives here; building blocks are
// AppSettings, SubscriptionManager, LinkConverter, XrayConfigBuilder,
// SingBoxConfigBuilder, PsiphonConfigBuilder, PingManager,
// ProcessManager and SystemProxy. (The legacy widget UI was removed;
// selection state is held in plain members, not hidden widgets.)
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    bool isXrayRunning() const;
    bool isPsiphonRunning() const;
    bool isRunning() const { return isXrayRunning() || isPsiphonRunning(); }
    bool isProxyApplied() const { return m_proxyApplied; }
    int appliedProxyPort() const { return m_appliedProxyPort; }
    bool usePsiphon() const { return m_usePsiphon; }
    void setUsePsiphon(bool on);
    bool tunMode() const { return m_tunMode; }
    void setTunMode(bool on);
    QString themeMode() const { return m_themeMode; }
    void setThemeMode(const QString &mode);
    QString tunEngine() const { return m_tunEngine; }
    void setTunEngine(const QString &engine);
    int activePsiphonRegion() const { return m_activePsiphonRegion; }
    QString activeRegionCode() const
    {
        return m_activePsiphonRegion >= 0 ? RegionCatalog::codeAt(m_activePsiphonRegion) : QString();
    }
    int currentRegionRow() const;
    QString engineNameText() const { return m_engineName.isEmpty() ? QStringLiteral("Xray") : m_engineName; }
    QString languageCode() const { return languageToString(m_lang); }
    QString appVersion() const { return QStringLiteral(APP_VERSION); }
    QString logText() const { return m_logText; }
    QVariantList configRows() const;
    QVariantList regionRows() const;
    bool isQuitting() const { return m_quitting; }
    void setQmlWindow(QQuickWindow *window) { m_qmlWindow = window; }
    void setQmlEngine(QQmlEngine *engine) { m_qmlEngine = engine; }

    void fetchSubscriptionUrl(const QString &url);
    bool addSingleConfigText(const QString &text);
    void selectConfig(int flatIndex);
    void pingConfig(int flatIndex);
    void pingSelected();
    void pingAllConfigs();
    void deleteConfig(int flatIndex);
    void deleteSubscriptionEntry(int entryIndex);
    void toggleGroup(int entryIndex);
    void updateSubscriptionEntry(int entryIndex);
    void toggleConnect();
    void selectRegion(int index);
    void pingRegion(int index);
    void setLanguageByCode(const QString &code);
    void quitCompletely();
    void clearLog();

signals:
    void uiStateChanged();
    void logChanged();
    void errorOccurred(const QString &message);

protected:

private slots:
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
    void rebuildTree(int restoreFlatIndex = -1);
    void persistLibrary();
    void loadLibrary(const AppSettingsData &saved);
    void startSubscriptionFetch(const QString &url);
    void pingAll();
    bool buildPingEngineConfig(int row, QString &binaryPath, QStringList &args);
    void onPingRowStarted(int row);
    void onPingRowFinished(int row, bool ok, bool timedOut, qint64 ms);
    void markConfigPingResult(int row, const QString &result, bool timedOut, bool ok, qint64 ms);
    void setConfigPingText(int row, const QString &text, const QColor &color);
    bool startPsiphonForRegion(int index);
    void pingRegionRow(int row);
    bool entryHostPort(const QString &payload, QString &host, int &port) const;
    void deleteConfigAtFlat(int flat);
    void deleteSubscriptionGroup(int entryIndex);
    bool writeCoreConfig(QString &binaryName, QStringList &args);
    bool startTunPreCore();
    void applyTunSelector(bool restartTun2Proxy = false);
    QString tunDnsServiceName() const;
    QString tunDnsBackupPath() const;
    void restoreTunDnsServers(bool allowElevatedFallback);
    void applyTunInterfaceDns();
    void removeTunInterfaceDns();
    QString defaultInterfaceName() const;
    void injectTunBind(QJsonObject &outbound, CoreEngine engine) const;
    bool writePsiphonConfigFile(int regionIndex, const QString &path);
    void appendLog(const QString &text);
    void updateStatus();
    void saveAllSettings();
    void applyProxy(bool enable);
    void applyLanguage();
    void setLanguage(AppLanguage lang);
    void shutdownCleanly();
    void showQmlWindow();
    QIcon makeTrayIcon() const;
    QString displayNameForEntry(const QString &payload) const;
    static QString displayNameForLink(const QString &link);

    struct LibraryEntry {
        bool isSubscription = false;
        QString url;           // subscription entries only
        QStringList links;     // subscription entries only
        QString payload;       // single entries only (URI or JSON text)
    };

    AppSettings m_settings;
    AppLanguage m_lang = AppLanguage::Fa;
    SubscriptionManager *m_subMgr = nullptr;
    ProcessManager *m_proc = nullptr;
    QTranslator *m_translator = nullptr;

    QList<LibraryEntry> m_entries;
    int m_selectedFlat = -1;
    int m_regionRow = -1;
    QSet<QString> m_collapsedSubUrls; // subscription URLs whose group is collapsed in the UI
    QStringList m_links;
    QStringList m_configPingSuffixes;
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
    bool m_quitting = false;
    bool m_proxyApplied = false;
    bool m_usePsiphon = true;
    bool m_tunMode = false;
    QString m_tunEngine = QStringLiteral("singbox"); // singbox | tun2proxy
    bool m_tunTransition = false; // reentrancy guard while elevated TUN start/stop waits pump events
    QString m_themeMode = QStringLiteral("system");
    QQmlEngine *m_qmlEngine = nullptr;
    int m_autoPingedRegion = -1;
    QString m_engineName;
    int m_appliedProxyPort = -1;
    bool m_trayHintShown = false;
    bool m_suppressConfigRestart = false;
    int m_pendingUpdateEntry = -1;

    PingManager *m_pinger = nullptr;

    int m_activePsiphonRegion = -1;
    bool m_suppressRegionRestart = false;
    bool m_regionPingInProgress = false;
    int m_regionPingTarget = -1;
    int m_regionPingRestore = -1;
    QElapsedTimer m_regionPingTimer;
    QNetworkAccessManager *m_net = nullptr;
};
