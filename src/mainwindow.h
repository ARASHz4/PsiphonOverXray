#pragma once

#include <QIcon>
#include <QMainWindow>
#include <QStringList>
#include <QSystemTrayIcon>
#include <QTranslator>

#include "AppSettings.h"
#include "Language.h"

class QAction;
class QComboBox;
class QLabel;
class QLineEdit;
class QMenu;
class QPlainTextEdit;
class QPushButton;

class ProcessManager;
class SubscriptionManager;

// UI only: all logic lives in AppSettings, SubscriptionManager, LinkConverter,
// XrayConfigBuilder, PsiphonConfigBuilder, ProcessManager and SystemProxy.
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
    void onLanguageChanged(int index);
    void fetchSubscription();
    void onLinksReady(const QStringList &links);
    void onFetchFailed(const QString &message);
    void onConnectedRegion(const QString &code);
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
    QString findBinaryHint() const; // kept for symmetry with ProcessManager docs
    QString supportDir() const;
    QString regionDir(int regionIndex) const;
    bool directMode() const;
    int currentProxyPort() const;
    bool writeXrayConfig();
    bool writePsiphonConfigFile(int regionIndex, const QString &path);
    void appendLog(const QString &text);
    void updateStatus();
    void retranslateUi();
    void saveAllSettings();
    void updateStatusStyle();
    void showAbout();
    void applyLanguage();
    void applyProxy(bool enable);
    void shutdownCleanly();
    QIcon makeTrayIcon() const;
    static QString displayNameForLink(const QString &link);

    AppSettings m_settings;
    AppLanguage m_lang = AppLanguage::Fa;
    SubscriptionManager *m_subMgr = nullptr;
    ProcessManager *m_proc = nullptr;

    QLabel *m_titleLabel = nullptr;
    QLabel *m_versionLabel = nullptr;
    QLabel *m_subLabel = nullptr;
    QLineEdit *m_subUrlEdit = nullptr;
    QPushButton *m_fetchBtn = nullptr;
    QLabel *m_configLabel = nullptr;
    QComboBox *m_configCombo = nullptr;
    QLabel *m_modeLabel = nullptr;
    QComboBox *m_modeCombo = nullptr;
    QLabel *m_langLabel = nullptr;
    QComboBox *m_langCombo = nullptr;
    QLabel *m_regionLabel = nullptr;
    QComboBox *m_regionCombo = nullptr;
    QLabel *m_portLabel = nullptr;
    QPushButton *m_startBtn = nullptr;
    QPushButton *m_stopBtn = nullptr;
    QPushButton *m_proxyBtn = nullptr;
    QPushButton *m_unproxyBtn = nullptr;
    QLabel *m_statusLabel = nullptr;
    QPlainTextEdit *m_logEdit = nullptr;

    QStringList m_links;

    QSystemTrayIcon *m_tray = nullptr;
    QMenu *m_settingsMenu = nullptr;
    QMenu *m_langMenu = nullptr;
    QAction *m_langFaAction = nullptr;
    QAction *m_langEnAction = nullptr;
    QAction *m_aboutAction = nullptr;
    QTranslator *m_translator = nullptr;
    QAction *m_showAction = nullptr;
    QAction *m_quitAction = nullptr;
    bool m_quitting = false;
    bool m_proxyApplied = false;
    bool m_trayHintShown = false;
};
