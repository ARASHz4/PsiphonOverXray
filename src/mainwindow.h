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
#include "ui_mainwindow.h"

class QAction;
class QNetworkReply;
class QPoint;
class QProcess;
class QTcpSocket;
class QNetworkAccessManager;
class QQmlEngine;
class QQuickWindow;
class QTreeWidgetItem;

class ProcessManager;
class SubscriptionManager;

// UI only: all logic lives in AppSettings, SubscriptionManager, LinkConverter,
// XrayConfigBuilder, SingBoxConfigBuilder, PsiphonConfigBuilder,
// ProcessManager and SystemProxy.
// The form is defined in mainwindow.ui (Qt Designer), so Qt handles layout
// direction (RTL for Persian) itself.
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // --- QML-facing API (used by qml/main.qml as `appController`) ---
    Q_PROPERTY(bool xrayRunning READ isXrayRunning NOTIFY uiStateChanged)
    Q_PROPERTY(bool psiphonRunning READ isPsiphonRunning NOTIFY uiStateChanged)
    Q_PROPERTY(bool running READ isRunning NOTIFY uiStateChanged)
    Q_PROPERTY(bool proxyApplied READ isProxyApplied NOTIFY uiStateChanged)
    Q_PROPERTY(int appliedProxyPort READ appliedProxyPort NOTIFY uiStateChanged)
    Q_PROPERTY(bool usePsiphon READ usePsiphon WRITE setUsePsiphon NOTIFY uiStateChanged)
    Q_PROPERTY(bool tunMode READ tunMode WRITE setTunMode NOTIFY uiStateChanged)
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

    bool isXrayRunning() const;
    bool isPsiphonRunning() const;
    bool isRunning() const { return isXrayRunning() || isPsiphonRunning(); }
    bool isProxyApplied() const { return m_proxyApplied; }
    int appliedProxyPort() const { return m_appliedProxyPort; }
    bool usePsiphon() const { return m_usePsiphon; }
    Q_INVOKABLE void setUsePsiphon(bool on);
    bool tunMode() const { return m_tunMode; }
    Q_INVOKABLE void setTunMode(bool on);
    QString themeMode() const { return m_themeMode; }
    Q_INVOKABLE void setThemeMode(const QString &mode);
    QString tunEngine() const { return m_tunEngine; }
    Q_INVOKABLE void setTunEngine(const QString &engine);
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

    Q_INVOKABLE void fetchSubscriptionUrl(const QString &url);
    Q_INVOKABLE bool addSingleConfigText(const QString &text);
    Q_INVOKABLE void selectConfig(int flatIndex);
    Q_INVOKABLE void pingConfig(int flatIndex);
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
    void errorOccurred(const QString &message);

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onRegionChanged(int index);
    void onPsiphonSwitchChanged(bool on);
    void onLinksReady(const QStringList &links);
    void onFetchFailed(const QString &message);
    void onConnectedRegion(const QString &code);
    void onRegionPingFinished(QNetworkReply *reply);
    void onConfigPingDone(QNetworkReply *reply);
    void onRegionContextMenu(const QPoint &pos);
    void onConfigContextMenu(const QPoint &pos);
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
    void showAddSubscriptionDialog();
    void showSingleConfigDialog();
    void startSubscriptionFetch(const QString &url);
    Q_INVOKABLE void pingSelected();
    void pingAll();
    void startPingForRow(int row);
    void stopPingTestProcess();
    void startPingProbe();
    void issuePingRequest();
    void markConfigPingResult(int row, const QString &result, bool timedOut, bool ok, qint64 ms);
    void setConfigPingText(int row, const QString &text, const QColor &color);
    bool startPsiphonForRegion(int index);
    void pingRegionRow(int row);
    void refreshConfigLabels();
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
    void updateStatusStyle();
    void applyPsiphonVisibility();
    void updatePortLabel();
    void retranslateUi();
    void saveAllSettings();
    void applyProxy(bool enable);
    void applyLanguage();
    void setLanguage(AppLanguage lang);
    void showAbout();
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

    Ui::MainWindow ui;
    AppSettings m_settings;
    AppLanguage m_lang = AppLanguage::Fa;
    SubscriptionManager *m_subMgr = nullptr;
    ProcessManager *m_proc = nullptr;
    QTranslator *m_translator = nullptr;

    QList<LibraryEntry> m_entries;
    QSet<QString> m_collapsedSubUrls; // subscription URLs whose group is collapsed in the UI
    QStringList m_links;
    QStringList m_configPingSuffixes;
    QList<QTreeWidgetItem *> m_flatItems;
    QString m_pendingSubUrl;
    QString m_lastSubscriptionUrl;

    QPushButton *m_addBtn = nullptr;

    QSystemTrayIcon *m_tray = nullptr;
    QQuickWindow *m_qmlWindow = nullptr;
    QString m_logText;
    QString m_lastUiStateKey;
    QStringList m_regionPingTexts;
    QStringList m_regionPingColors;
    QAction *m_showAction = nullptr;
    QAction *m_quitAction = nullptr;
    QAction *m_addSubAction = nullptr;
    QAction *m_addSingleAction = nullptr;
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
    QLabel *m_statusConnLabel = nullptr;
    QLabel *m_statusProxyLabel = nullptr;
    QLabel *m_statusPsiphonLabel = nullptr;
    int m_appliedProxyPort = -1;
    bool m_trayHintShown = false;
    bool m_suppressConfigRestart = false;
    int m_pendingUpdateEntry = -1;

    QTcpSocket *m_pingSocket = nullptr;
    QElapsedTimer m_pingTimer;
    bool m_pingAllActive = false;
    int m_pingEndRow = -1;
    int m_pingNextRow = -1;
    QProcess *m_pingProc = nullptr;
    QNetworkAccessManager *m_pingNet = nullptr;
    QNetworkReply *m_pingReply = nullptr;
    int m_pingCurrentRow = -1;
    QTcpSocket *m_pingProbe = nullptr;
    QElapsedTimer m_pingProbeTimer;
    int m_pingAttempts = 0;     // GETs issued for the current row
    int m_pingSuccesses = 0;    // successful GETs (measured twice, keep min)
    qint64 m_pingBestMs = -1;
    bool m_pingTimedOut = false;

    int m_activePsiphonRegion = -1;
    bool m_suppressRegionRestart = false;
    bool m_regionPingInProgress = false;
    int m_regionPingTarget = -1;
    int m_regionPingRestore = -1;
    QElapsedTimer m_regionPingTimer;
    QNetworkAccessManager *m_net = nullptr;
};
