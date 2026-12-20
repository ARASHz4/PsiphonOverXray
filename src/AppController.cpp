#include "AppController.h"

#include "mainwindow.h"

AppController::AppController(MainWindow *backend, QObject *parent)
    : QObject(parent), m_backend(backend)
{
    connect(m_backend, &MainWindow::uiStateChanged, this, &AppController::uiStateChanged);
    connect(m_backend, &MainWindow::logChanged, this, &AppController::logChanged);
    connect(m_backend, &MainWindow::errorOccurred, this, &AppController::errorOccurred);
}

bool AppController::xrayRunning() const { return m_backend->isXrayRunning(); }
bool AppController::psiphonRunning() const { return m_backend->isPsiphonRunning(); }
bool AppController::running() const { return m_backend->isRunning(); }
bool AppController::proxyApplied() const { return m_backend->isProxyApplied(); }
int AppController::appliedProxyPort() const { return m_backend->appliedProxyPort(); }
bool AppController::usePsiphon() const { return m_backend->usePsiphon(); }
void AppController::setUsePsiphon(bool on) { m_backend->setUsePsiphon(on); }
bool AppController::tunMode() const { return m_backend->tunMode(); }
void AppController::setTunMode(bool on) { m_backend->setTunMode(on); }
QString AppController::themeMode() const { return m_backend->themeMode(); }
void AppController::setThemeMode(const QString &mode) { m_backend->setThemeMode(mode); }
QString AppController::tunEngine() const { return m_backend->tunEngine(); }
void AppController::setTunEngine(const QString &engine) { m_backend->setTunEngine(engine); }
int AppController::activeRegionIndex() const { return m_backend->activePsiphonRegion(); }
QString AppController::activeRegionCode() const { return m_backend->activeRegionCode(); }
int AppController::selectedRegionIndex() const { return m_backend->currentRegionRow(); }
QString AppController::engineName() const { return m_backend->engineNameText(); }
QString AppController::language() const { return m_backend->languageCode(); }
QString AppController::version() const { return m_backend->appVersion(); }
QString AppController::logText() const { return m_backend->logText(); }
QVariantList AppController::configRows() const { return m_backend->configRows(); }
QVariantList AppController::regions() const { return m_backend->regionRows(); }
bool AppController::quitting() const { return m_backend->isQuitting(); }

void AppController::fetchSubscriptionUrl(const QString &url) { m_backend->fetchSubscriptionUrl(url); }
bool AppController::addSingleConfigText(const QString &text) { return m_backend->addSingleConfigText(text); }
void AppController::selectConfig(int flatIndex) { m_backend->selectConfig(flatIndex); }
void AppController::pingConfig(int flatIndex) { m_backend->pingConfig(flatIndex); }
void AppController::pingSelected() { m_backend->pingSelected(); }
void AppController::pingAllConfigs() { m_backend->pingAllConfigs(); }
void AppController::deleteConfig(int flatIndex) { m_backend->deleteConfig(flatIndex); }
void AppController::deleteSubscriptionEntry(int entryIndex) { m_backend->deleteSubscriptionEntry(entryIndex); }
void AppController::toggleGroup(int entryIndex) { m_backend->toggleGroup(entryIndex); }
void AppController::updateSubscriptionEntry(int entryIndex) { m_backend->updateSubscriptionEntry(entryIndex); }
void AppController::toggleConnect() { m_backend->toggleConnect(); }
void AppController::selectRegion(int index) { m_backend->selectRegion(index); }
void AppController::pingRegion(int index) { m_backend->pingRegion(index); }
void AppController::setLanguageByCode(const QString &code) { m_backend->setLanguageByCode(code); }
void AppController::quitCompletely() { m_backend->quitCompletely(); }
void AppController::clearLog() { m_backend->clearLog(); }
