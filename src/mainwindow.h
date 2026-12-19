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
class QTcpSocket;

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
    void onModeChanged(int index);
    void fetchSubscription();
    void addSingleConfig();
    void onLinksReady(const QStringList &links);
    void onFetchFailed(const QString &message);
    void onConnectedRegion(const QString &code);
    void onPingSocketDone();
    void onConfigChanged(int index);
    void startAll();
    void stopAll();
    void applySystemProxy();
    void removeSystemProxy();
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
    bool directMode() const;
    int currentProxyPort() const;
    bool writeCoreConfig(QString &binaryName, QStringList &args);
    bool writePsiphonConfigFile(int regionIndex, const QString &path);
    void appendLog(const QString &text);
    void updateStatus();
    void updateStatusStyle();
    void updatePortLabel();
    void retranslateUi();
    void saveAllSettings();
    void applyProxy(bool enable);
    void applyLanguage();
    void setLanguage(AppLanguage lang);
    void showAbout();
    void shutdownCleanly();
    void pingSelected();
    void pingAll();
    void startPingForRow(int row);
    bool entryHostPort(const QString &payload, QString &host, int &port) const;
    QIcon makeTrayIcon() const;
    static QString displayNameForLink(const QString &link);
    QString displayNameForEntry(const QString &payload) const;

    Ui::MainWindow ui;
    AppSettings m_settings;
    AppLanguage m_lang = AppLanguage::Fa;
    SubscriptionManager *m_subMgr = nullptr;
    ProcessManager *m_proc = nullptr;
    QTranslator *m_translator = nullptr;

    QStringList m_links;

    QSystemTrayIcon *m_tray = nullptr;
    QAction *m_showAction = nullptr;
    QAction *m_quitAction = nullptr;
    bool m_quitting = false;
    bool m_proxyApplied = false;
    bool m_trayHintShown = false;
    bool m_suppressConfigRestart = false;
    QTcpSocket *m_pingSocket = nullptr;
    QElapsedTimer m_pingTimer;
    bool m_pingAllActive = false;
    int m_pingNextRow = -1;
};
