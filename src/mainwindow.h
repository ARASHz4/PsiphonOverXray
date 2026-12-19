#pragma once

#include <QIcon>
#include <QMainWindow>
#include <QProcess>
#include <QStringList>
#include <QSystemTrayIcon>

class QComboBox;
class QLabel;
class QLineEdit;
class QNetworkAccessManager;
class QNetworkReply;
class QPlainTextEdit;
class QPushButton;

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
    void onSubscriptionFinished(QNetworkReply *reply);
    void startAll();
    void stopAll();
    void applySystemProxy();
    void removeSystemProxy();
    void trayActivated(QSystemTrayIcon::ActivationReason reason);
    void quitApp();

private:
    QString findBinary(const QString &name) const;
    QString supportDir() const;
    int socksPortFor(int regionIndex) const;
    int httpPortFor(int regionIndex) const;
    bool directMode() const;
    int currentProxyPort() const;
    bool writeXrayConfig();
    bool writePsiphonConfig(int regionIndex, const QString &path);
    void appendLog(const QString &text);
    void updateStatus();
    void applyProxy(bool enable);
    void shutdownCleanly();
    QIcon makeTrayIcon() const;
    void loadSettings();
    void saveSettings();
    QString displayNameForLink(const QString &link) const;

    QLineEdit *m_subUrlEdit = nullptr;
    QPushButton *m_fetchBtn = nullptr;
    QComboBox *m_configCombo = nullptr;
    QComboBox *m_modeCombo = nullptr;
    QComboBox *m_regionCombo = nullptr;
    QLabel *m_regionLabel = nullptr;
    QLabel *m_portLabel = nullptr;
    QLabel *m_statusLabel = nullptr;
    QPlainTextEdit *m_logEdit = nullptr;

    QNetworkAccessManager *m_net = nullptr;
    QStringList m_links;

    QProcess *m_xray = nullptr;
    QProcess *m_psiphon = nullptr;
    int m_xraySocksPort = 18080;

    QSystemTrayIcon *m_tray = nullptr;
    bool m_quitting = false;
    bool m_proxyApplied = false;
    bool m_trayHintShown = false;
};
