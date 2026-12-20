#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

class MainWindow;

// Presentation layer between QML and the MainWindow backend: owns every
// Q_PROPERTY / Q_INVOKABLE exposed to QML as `appController` and forwards
// to MainWindow, re-emitting its change signals under its own name.
// MainWindow itself carries no QML surface anymore.
class AppController : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool xrayRunning READ xrayRunning NOTIFY uiStateChanged)
    Q_PROPERTY(bool psiphonRunning READ psiphonRunning NOTIFY uiStateChanged)
    Q_PROPERTY(bool running READ running NOTIFY uiStateChanged)
    Q_PROPERTY(bool proxyApplied READ proxyApplied NOTIFY uiStateChanged)
    Q_PROPERTY(int appliedProxyPort READ appliedProxyPort NOTIFY uiStateChanged)
    Q_PROPERTY(bool usePsiphon READ usePsiphon WRITE setUsePsiphon NOTIFY uiStateChanged)
    Q_PROPERTY(bool tunMode READ tunMode WRITE setTunMode NOTIFY uiStateChanged)
    Q_PROPERTY(QString themeMode READ themeMode WRITE setThemeMode NOTIFY uiStateChanged)
    Q_PROPERTY(QString tunEngine READ tunEngine WRITE setTunEngine NOTIFY uiStateChanged)
    Q_PROPERTY(int activeRegionIndex READ activeRegionIndex NOTIFY uiStateChanged)
    Q_PROPERTY(QString activeRegionCode READ activeRegionCode NOTIFY uiStateChanged)
    Q_PROPERTY(int selectedRegionIndex READ selectedRegionIndex NOTIFY uiStateChanged)
    Q_PROPERTY(QString engineName READ engineName NOTIFY uiStateChanged)
    Q_PROPERTY(QString language READ language NOTIFY uiStateChanged)
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString logText READ logText NOTIFY logChanged)
    Q_PROPERTY(QVariantList configRows READ configRows NOTIFY uiStateChanged)
    Q_PROPERTY(QVariantList regions READ regions NOTIFY uiStateChanged)
    Q_PROPERTY(bool quitting READ quitting NOTIFY uiStateChanged)

public:
    explicit AppController(MainWindow *backend, QObject *parent = nullptr);

    bool xrayRunning() const;
    bool psiphonRunning() const;
    bool running() const;
    bool proxyApplied() const;
    int appliedProxyPort() const;
    bool usePsiphon() const;
    Q_INVOKABLE void setUsePsiphon(bool on);
    bool tunMode() const;
    Q_INVOKABLE void setTunMode(bool on);
    QString themeMode() const;
    Q_INVOKABLE void setThemeMode(const QString &mode);
    QString tunEngine() const;
    Q_INVOKABLE void setTunEngine(const QString &engine);
    int activeRegionIndex() const;
    QString activeRegionCode() const;
    int selectedRegionIndex() const;
    QString engineName() const;
    QString language() const;
    QString version() const;
    QString logText() const;
    QVariantList configRows() const;
    QVariantList regions() const;
    bool quitting() const;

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
    void errorOccurred(const QString &message);

private:
    MainWindow *m_backend = nullptr;
};
