#pragma once

#include <QElapsedTimer>
#include <QIcon>
#include <QMainWindow>
#include <QStringList>
#include <QSystemTrayIcon>
#include <QTranslator>

#include "AppSettings.h"
#include "Language.h"
#include "ui_mainwindow.h"

class QAction;
class QNetworkReply;
class QPoint;
class QProcess;
class QTcpSocket;
class QNetworkAccessManager;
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
    QString trText(const char *fa, const char *en) const
    {
        (void)fa;
        return tr(en);
    }
    QString supportDir() const;
    QString regionDir(int regionIndex) const;
    int currentProxyPort() const;
    int currentRegionRow() const;
    int selectedFlatIndex() const;
    void rebuildTree(int restoreFlatIndex = -1);
    void persistLibrary();
    void loadLibrary(const AppSettingsData &saved);
    void showAddSubscriptionDialog();
    void showSingleConfigDialog();
    void startSubscriptionFetch(const QString &url);
    void pingSelected();
    void pingAll();
    void startPingForRow(int row);
    void stopPingTestProcess();
    void markConfigPingResult(int row, const QString &result, bool timedOut, bool ok, qint64 ms);
    bool startPsiphonForRegion(int index);
    void pingRegionRow(int row);
    void refreshConfigLabels();
    bool entryHostPort(const QString &payload, QString &host, int &port) const;
    void deleteConfigAtFlat(int flat);
    void deleteSubscriptionGroup(int entryIndex);
    bool writeCoreConfig(QString &binaryName, QStringList &args);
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
    QStringList m_links;
    QStringList m_configPingSuffixes;
    QList<QTreeWidgetItem *> m_flatItems;
    QString m_pendingSubUrl;
    QString m_lastSubscriptionUrl;

    QPushButton *m_addBtn = nullptr;

    QSystemTrayIcon *m_tray = nullptr;
    QAction *m_showAction = nullptr;
    QAction *m_quitAction = nullptr;
    QAction *m_addSubAction = nullptr;
    QAction *m_addSingleAction = nullptr;
    bool m_quitting = false;
    bool m_proxyApplied = false;
    bool m_usePsiphon = true;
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

    int m_activePsiphonRegion = -1;
    bool m_suppressRegionRestart = false;
    bool m_regionPingInProgress = false;
    int m_regionPingTarget = -1;
    int m_regionPingRestore = -1;
    QElapsedTimer m_regionPingTimer;
    QNetworkAccessManager *m_net = nullptr;
};
