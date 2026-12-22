#include "AppController.h"

#include <QAction>
#include <QActionGroup>
#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QQmlEngine>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QRegularExpression>
#include <QListWidget>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QHostInfo>
#include <QPointer>
#include <QProcess>
#include <QTcpSocket>
#include <QProcess>
#include <QTcpSocket>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QUrl>
#include <QVBoxLayout>

#if defined(Q_OS_MACOS)
#include <objc/runtime.h>
// objc_msgSend is unusable from plain C++ (declared with no prototype);
// declare the variadic form ourselves.
extern "C" id objc_msgSend(id receiver, SEL selector, ...);
#endif

#include "Version.h"

#include "LibraryManager.h"
#include "TunManager.h"
#include "LinkConverter.h"
#include "ProcessManager.h"
#include "PingManager.h"
#include <utility>

#include "PsiphonConfigBuilder.h"
#include "RegionCatalog.h"
#include "SingBoxConfigBuilder.h"
#include "SubscriptionManager.h"
#include "SystemProxy.h"
#include "XrayConfigBuilder.h"

namespace {
const int kRegionPingTimeoutMs = 10000;
QColor pingColorForMs(qint64 ms)
{
    return ms < 300 ? QColor(22, 163, 74) : (ms < 1000 ? QColor(217, 119, 6) : QColor(220, 38, 38));
}

#if defined(Q_OS_MACOS)
// Clicking the Dock icon while our window is hidden in the tray calls
// -[NSApplicationDelegate applicationShouldHandleReopen:hasVisibleWindows:]
// on Qt's delegate. Qt shows nothing for it, so swizzle that one method:
// run the original, then bring our window back via the controller slot.
AppController *g_dockReopenTarget = nullptr;
IMP g_originalReopen = nullptr;

BOOL dockReopenImp(id self, SEL cmd, id sender, BOOL hasVisibleWindows)
{
    if (g_originalReopen) {
        auto orig = reinterpret_cast<BOOL (*)(id, SEL, id, BOOL)>(g_originalReopen);
        orig(self, cmd, sender, hasVisibleWindows);
    }
    if (g_dockReopenTarget)
        QMetaObject::invokeMethod(g_dockReopenTarget, "dockReopen", Qt::QueuedConnection);
    return YES;
}

void installDockReopenSwizzle(AppController *target)
{
    g_dockReopenTarget = target;
    id app = objc_msgSend(reinterpret_cast<id>(objc_getClass("NSApplication")), sel_registerName("sharedApplication"));
    if (!app)
        return;
    id delegate = objc_msgSend(app, sel_registerName("delegate"));
    if (!delegate)
        return;
    SEL sel = sel_registerName("applicationShouldHandleReopen:hasVisibleWindows:");
    Class cls = object_getClass(delegate);
    // Qt's delegate does not implement this selector (AppKit only sends
    // reopen to delegates that respond to it), so add the method to its
    // class; if a given Qt version does implement it, exchange instead.
    if (class_addMethod(cls, sel, reinterpret_cast<IMP>(&dockReopenImp), "B@:@B"))
        return;
    Method method = class_getInstanceMethod(cls, sel);
    if (!method)
        return;
    g_originalReopen = method_getImplementation(method);
    method_setImplementation(method, reinterpret_cast<IMP>(&dockReopenImp));
}
#endif
} // namespace

bool AppController::tunMode() const { return m_tun->mode(); }
bool AppController::tunRunning() const { return m_proc && m_proc->tunRunning(); }
QString AppController::tunEngine() const { return m_tun->engine(); }

bool AppController::isXrayRunning() const
{
    return m_proc && m_proc->xrayRunning();
}

bool AppController::isPsiphonRunning() const
{
    return m_proc && m_proc->psiphonRunning();
}

AppController::AppController(QObject *parent)
    : QObject(parent),
      m_subMgr(new SubscriptionManager(this)),
      m_proc(new ProcessManager(this))
{
    m_library = new LibraryManager(this);
    connect(m_library, &LibraryManager::changed, this, [this]() { updateStatus(); });
    const AppSettingsData saved = m_settings.load();
    m_lang = languageFromString(saved.language);
    m_usePsiphon = saved.usePsiphon;
    m_useSystemProxy = saved.systemProxyMode;
    m_tun = new TunManager(m_proc, supportDir(), this);
    m_tun->setMode(saved.tunMode);
    m_tun->setEngine(saved.tunEngine);
    connect(m_tun, &TunManager::logLine, this, &AppController::appendLog);
    connect(m_tun, &TunManager::errorOccurred, this, &AppController::errorOccurred);
    connect(m_tun, &TunManager::stateChanged, this, [this]() { updateStatus(); });
    m_themeMode = (saved.themeMode == QStringLiteral("light") || saved.themeMode == QStringLiteral("dark"))
                      ? saved.themeMode
                      : QStringLiteral("system");
    m_lastSubscriptionUrl = saved.subscriptionUrl;
    applyLanguage();

    m_regionPingTexts.assign(RegionCatalog::count(), QString());
    m_regionPingColors.assign(RegionCatalog::count(), QStringLiteral("#9ca3af"));

    connect(m_subMgr, &SubscriptionManager::linksReady, this, &AppController::onLinksReady);
    connect(m_subMgr, &SubscriptionManager::fetchFailed, this, &AppController::onFetchFailed);
    connect(m_proc, &ProcessManager::output, this, &AppController::appendLog);
    connect(m_proc, &ProcessManager::stateChanged, this, [this]() { updateStatus(); });
    connect(m_proc, &ProcessManager::connectedRegion, this, &AppController::onConnectedRegion);

    m_net = new QNetworkAccessManager(this);
    m_net->setProxy(QNetworkProxy(QNetworkProxy::Socks5Proxy, QStringLiteral("127.0.0.1"),
                                  RegionCatalog::kPsiphonSocksPort));
    connect(m_net, &QNetworkAccessManager::finished, this, &AppController::onRegionPingFinished);

    m_pinger = new PingManager(this);
    m_pinger->setEngineProvider([this](int row, QString &bin, QStringList &args) {
        return buildPingEngineConfig(row, bin, args);
    });
    connect(m_pinger, &PingManager::rowStarted, this, &AppController::onPingRowStarted);
    connect(m_pinger, &PingManager::engineStarted, this, [this](int row) {
        appendLog(trText("Testing config %1 ...").arg(row + 1));
    });
    connect(m_pinger, &PingManager::rowFinished, this, &AppController::onPingRowFinished);
    connect(m_pinger, &PingManager::logLine, this, &AppController::appendLog);
    connect(m_pinger, &PingManager::allFinished, this, [this]() { appendLog(trText("Ping all finished.")); });

    m_tray = new QSystemTrayIcon(makeTrayIcon(false, false), this);
    auto *trayMenu = new QMenu(); // no widget parent (controller is a QObject); tray takes ownership
    m_connectAction = trayMenu->addAction(trText("Connect"), this, [this]() { toggleConnection(); });
    m_psiphonAction = trayMenu->addAction(trText("Use Psiphon tunnel"), this,
                                          [this](bool on) { setUsePsiphon(on); });
    m_psiphonAction->setCheckable(true);
    trayMenu->addSeparator();
    m_showAction = trayMenu->addAction(trText("Show window"), this, [this]() { showQmlWindow(); });
    trayMenu->addSeparator();
    m_quitAction = trayMenu->addAction(trText("Quit completely"), this, [this]() { quitApp(); });
    m_tray->setContextMenu(trayMenu);
    refreshTray();
    connect(m_tray, &QSystemTrayIcon::activated, this, &AppController::trayActivated);
    m_tray->show();
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() { shutdownCleanly(); });
#if defined(Q_OS_MACOS)
    installDockReopenSwizzle(this); // Dock-icon click while hidden reopens the window
#endif

    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this]() { updateStatus(); });
    timer->start(1000);

    m_trafficProc = new QProcess(this);
    m_trafficProc->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_trafficProc, &QProcess::finished, this, [this](int, QProcess::ExitStatus) { parseTrafficSample(); });
    m_trafficTimer = new QTimer(this);
    m_trafficTimer->setInterval(2500);
    connect(m_trafficTimer, &QTimer::timeout, this, [this]() { sampleTraffic(); });

    // Apply persisted library + selections (programmatic changes must not restart processes)
    m_suppressConfigRestart = true;
    m_library->load(saved);
    const int codeIdx = saved.regionCode.isEmpty() ? -1 : RegionCatalog::indexOfCode(saved.regionCode);
    const int wantRow = codeIdx >= 0 ? codeIdx : saved.regionIndex;
    if (wantRow >= 0 && wantRow < RegionCatalog::count())
        m_regionRow = wantRow;
    else
        m_regionRow = 0; // no country selected yet: default to the first one
    m_suppressConfigRestart = false;

    // Re-adopt a TUN pre-core left running by a previous session (crash/kill),
    // so it can be stopped cleanly instead of holding the utun interface.
    {
        QFile pidFile(supportDir() + QStringLiteral("/tun.pid"));
        if (pidFile.open(QIODevice::ReadOnly)) {
            bool okNum = false;
            const qint64 pid = QString::fromUtf8(pidFile.readAll()).trimmed().toLongLong(&okNum);
            if (okNum && pid > 0)
                m_proc->adoptTunPid(pid);
        }
    }
    // If a previous session died with the tunnel DNS still pointed at the
    // (now dead) utun, restore the saved servers before anything else.
    m_tun->recoverOnStartup();
    // Drop stale pidfiles from dead sessions so they don't look alive.
    if (!m_proc->tunRunning()) {
        QFile::remove(supportDir() + QStringLiteral("/tun.pid"));
        QFile::remove(supportDir() + QStringLiteral("/tun-core.pid"));
    }

    onRegionChanged(currentRegionRow());
    if (!m_library->links().isEmpty())
        appendLog(trText("Saved configs loaded."));
    updateStatus();
}

AppController::~AppController()
{
    stopAll();
}

void AppController::trayActivated(QSystemTrayIcon::ActivationReason reason)
{
    if (reason == QSystemTrayIcon::DoubleClick || reason == QSystemTrayIcon::Trigger)
        showQmlWindow();
}

void AppController::quitApp()
{
    m_quitting = true;
    shutdownCleanly();
    qApp->quit();
}

bool AppController::restoreWindowState(QQuickWindow *window)
{
    if (!window)
        return false;
    const AppSettings::WindowGeometry g = m_settings.windowGeometry();
    if (g.valid)
        window->setGeometry(g.x, g.y, g.width, g.height);
    if (!m_windowSaveTimer) {
        m_windowSaveTimer = new QTimer(this);
        m_windowSaveTimer->setSingleShot(true);
        m_windowSaveTimer->setInterval(500);
        connect(m_windowSaveTimer, &QTimer::timeout, this, [this]() { saveWindowState(); });
    }
    auto schedule = [this]() {
        if (m_windowSaveTimer)
            m_windowSaveTimer->start();
    };
    connect(window, &QWindow::xChanged, this, schedule);
    connect(window, &QWindow::yChanged, this, schedule);
    connect(window, &QWindow::widthChanged, this, schedule);
    connect(window, &QWindow::heightChanged, this, schedule);
    connect(window, &QWindow::visibilityChanged, this, schedule);
    return g.maximized;
}

void AppController::saveWindowState()
{
    if (!m_qmlWindow)
        return;
    const QWindow::Visibility vis = m_qmlWindow->visibility();
    const bool maximized = (m_qmlWindow->windowState() & Qt::WindowMaximized)
                           || vis == QWindow::Maximized || vis == QWindow::FullScreen;
    if (maximized) {
        // Keep the last normal-mode geometry; only the flag changes.
        const AppSettings::WindowGeometry prev = m_settings.windowGeometry();
        m_settings.setWindowGeometry(prev.x, prev.y, prev.width, prev.height, true);
    } else if (vis == QWindow::Windowed || vis == QWindow::Hidden) {
        m_settings.setWindowGeometry(m_qmlWindow->x(), m_qmlWindow->y(),
                                      m_qmlWindow->width(), m_qmlWindow->height(), false);
    }
    // Minimized: keep the previously saved geometry untouched.
}

void AppController::shutdownCleanly()
{
    saveWindowState();
    m_wantConnected = false;
    m_quitting = true;
    m_proc->stopAll();
    m_tun->cleanupAfterStop();
    if (m_proxyApplied) {
        QString err;
        if (SystemProxy::remove(err))
            m_proxyApplied = false;
    }
}

QIcon AppController::makeTrayIcon(bool connected, bool psiphon) const
{
    // State is encoded twice so it stays readable at menu-bar size:
    // background color (gray / green / violet) plus a status dot
    // (red when disconnected, green when connected).
    const QColor bg = psiphon ? QColor(124, 58, 237)
                              : (connected ? QColor(22, 163, 74) : QColor(107, 114, 128));
    const QColor dot = connected ? QColor(34, 197, 94) : QColor(239, 68, 68);
    QPixmap pix(64, 64);
    pix.fill(Qt::transparent);
    QPainter painter(&pix);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(bg);
    painter.setPen(Qt::NoPen);
    painter.drawRoundedRect(2, 2, 60, 60, 12, 12);
    painter.setPen(Qt::white);
    QFont font = painter.font();
    font.setPointSize(32);
    font.setBold(true);
    painter.setFont(font);
    painter.drawText(QRect(0, 0, 64, 60), Qt::AlignCenter, QStringLiteral("P"));
    painter.setBrush(Qt::white);
    painter.drawEllipse(QPoint(48, 48), 11, 11);
    painter.setBrush(dot);
    painter.drawEllipse(QPoint(48, 48), 8, 8);
    return QIcon(pix);
}

void AppController::refreshTray()
{
    if (!m_tray)
        return;
    const bool engine = isXrayRunning();
    const bool psiphon = isPsiphonRunning();
    m_tray->setIcon(makeTrayIcon(engine || psiphon, psiphon));
    QString state;
    if (psiphon && m_activePsiphonRegion >= 0)
        state = trText("Connected via Psiphon (%1)").arg(RegionCatalog::codeAt(m_activePsiphonRegion));
    else if (psiphon)
        state = trText("Connected via Psiphon");
    else if (engine)
        state = trText("Connected");
    else
        state = trText("Disconnected");
    m_tray->setToolTip(QStringLiteral("PsiphonOverXray v") + QStringLiteral(APP_VERSION)
                       + QStringLiteral(" — ") + state);
    if (m_connectAction)
        m_connectAction->setText(engine || psiphon ? trText("Disconnect") : trText("Connect"));
    if (m_psiphonAction) {
        m_psiphonAction->setText(trText("Use Psiphon tunnel"));
        m_psiphonAction->setChecked(m_usePsiphon);
        m_psiphonAction->setEnabled(engine); // the tunnel needs the engine first
    }
    if (m_showAction)
        m_showAction->setText(trText("Show window"));
    if (m_quitAction)
        m_quitAction->setText(trText("Quit completely"));
}

QString AppController::supportDir() const
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(dir);
    return dir;
}

QString AppController::regionDir(int regionIndex) const
{
    return supportDir() + QDir::separator() + QStringLiteral("psiphon-") +
           RegionCatalog::codeAt(regionIndex).toLower();
}


int AppController::currentRegionRow() const
{
    return m_regionRow;
}

int AppController::currentProxyPort() const
{
    return m_proc->psiphonRunning() ? RegionCatalog::kPsiphonSocksPort : RegionCatalog::kXraySocksPort;
}

int AppController::selectedFlatIndex() const
{
    return m_library->selectedFlat();
}

QString AppController::displayNameForEntry(const QString &payload) const
{
    const QString t = payload.trimmed();
    if (!t.startsWith(QLatin1Char('{')))
        return LibraryManager::displayNameForLink(t);
    const QJsonDocument doc = QJsonDocument::fromJson(t.toUtf8());
    if (!doc.isObject())
        return trText("Single JSON config");
    const QJsonObject root = doc.object();
    const QString remarks = root.value(QStringLiteral("remarks")).toString();
    if (!remarks.isEmpty())
        return remarks;
    const QJsonArray obs = root.value(QStringLiteral("outbounds")).toArray();
    auto summarize = [this](const QJsonObject &ob) -> QString {
        const QString proto = ob.value(QStringLiteral("protocol")).toString();
        const QString type = ob.value(QStringLiteral("type")).toString();
        const QString name = !proto.isEmpty() ? proto : type;
        const QJsonObject settings = ob.value(QStringLiteral("settings")).toObject();
        QString addr;
        int port = 0;
        const QJsonArray vnext = settings.value(QStringLiteral("vnext")).toArray();
        const QJsonArray servers = settings.value(QStringLiteral("servers")).toArray();
        if (!vnext.isEmpty()) {
            addr = vnext.first().toObject().value(QStringLiteral("address")).toString();
            port = vnext.first().toObject().value(QStringLiteral("port")).toVariant().toInt();
        } else if (!servers.isEmpty()) {
            addr = servers.first().toObject().value(QStringLiteral("address")).toString();
            port = servers.first().toObject().value(QStringLiteral("port")).toVariant().toInt();
        } else {
            addr = ob.value(QStringLiteral("server")).toString();
            port = ob.value(QStringLiteral("server_port")).toVariant().toInt();
        }
        if (addr.isEmpty())
            return trText("Single JSON config");
        return QStringLiteral("%1://%2:%3").arg(name, addr, QString::number(port));
    };
    if (!obs.isEmpty())
        return summarize(obs.first().toObject());
    if (root.contains(QStringLiteral("protocol")) || root.contains(QStringLiteral("type")))
        return summarize(root);
    return trText("Single JSON config");
}

void AppController::saveAllSettings()
{
    AppSettingsData d;
    d.subscriptionUrl = m_lastSubscriptionUrl;
    d.configLinks = m_library->links();
    d.selectedConfigIndex = selectedFlatIndex();
    d.regionIndex = currentRegionRow();
    d.regionCode = RegionCatalog::codeAt(currentRegionRow());
    d.modeIndex = 0;
    d.tunMode = m_tun->mode();
    d.tunEngine = m_tun->engine();
    d.themeMode = m_themeMode;
    d.language = languageToString(m_lang);
    m_settings.save(d);
    m_library->persist();
}

void AppController::applyLanguage()
{
    // App-wide direction for Qt Quick Controls mirroring (the QML side
    // binds LayoutMirroring to the language property).
    qApp->setLayoutDirection(m_lang == AppLanguage::Fa ? Qt::RightToLeft : Qt::LeftToRight);
    if (m_translator) {
        qApp->removeTranslator(m_translator);
        delete m_translator;
        m_translator = nullptr;
    }
    if (m_lang == AppLanguage::Fa) {
        m_translator = new QTranslator(this);
        bool ok = m_translator->load(QStringLiteral("psiphonoverxray_fa"), QStringLiteral(":/i18n"));
        if (!ok)
            ok = m_translator->load(QStringLiteral(":/translations/psiphonoverxray_fa"));
        if (ok) {
            qApp->installTranslator(m_translator);
        } else {
            delete m_translator;
            m_translator = nullptr;
            appendLog(QStringLiteral("Warning: psiphonoverxray_fa.qm not loaded; using English source strings."));
        }
    }
    // QML qsTr() bindings only re-evaluate when the engine retranslates;
    // without this, most of the QML page keeps the old language after a switch.
    if (m_qmlEngine)
        m_qmlEngine->retranslate();
    refreshTray(); // QAction texts are set once at creation; re-apply in the new language
}

void AppController::setThemeMode(const QString &mode)
{
    const QString normalized = (mode == QStringLiteral("light") || mode == QStringLiteral("dark"))
                                   ? mode
                                   : QStringLiteral("system");
    if (m_themeMode == normalized)
        return;
    m_themeMode = normalized;
    m_settings.setThemeMode(normalized);
    emit uiStateChanged();
}

void AppController::setLanguage(AppLanguage lang)
{
    m_lang = lang;
    m_settings.setLanguage(languageToString(m_lang));
    applyLanguage();
    updateStatus();
}

void AppController::onRegionChanged(int index)
{
    if (index < 0)
        return;
    m_settings.setRegion(index, RegionCatalog::codeAt(index));
    if (m_suppressRegionRestart)
        return;
    if (m_proc->xrayRunning() && (!m_proc->psiphonRunning() || index != m_activePsiphonRegion))
        startPsiphonForRegion(index);
}

bool AppController::startPsiphonForRegion(int index)
{
    if (index < 0 || index >= RegionCatalog::count())
        return false;
    const QString bin = m_proc->findBinary(QStringLiteral("psiphon-tunnel-core"));
    if (bin.isEmpty()) {
        appendLog(trText("Psiphon binary not found."));
        return false;
    }
    const QString base = regionDir(index);
    QDir().mkpath(base);
    const QString cfg = base + QStringLiteral("/psiphon.config");
    if (!writePsiphonConfigFile(index, cfg)) {
        appendLog(trText("Failed to write Psiphon config."));
        return false;
    }
    appendLog(trText("Starting Psiphon %1 on SOCKS port %2...")
                  .arg(RegionCatalog::codeAt(index), QString::number(RegionCatalog::kPsiphonSocksPort)));
    m_proc->restartPsiphon(bin, cfg, base);
    if (m_proc->psiphonRunning()) {
        m_activePsiphonRegion = index;
        m_wantPsiphon = true;
        m_psiphonConnecting = true; // until the ConnectedServerRegion notice (or timeout)
        applyTunSelector(true); // TUN traffic now exits via Psiphon
        QTimer::singleShot(20000, this, [this, index]() {
            if (m_activePsiphonRegion == index && m_psiphonConnecting) {
                m_psiphonConnecting = false;
                updateStatus();
            }
            if (m_usePsiphon && m_proc->psiphonRunning() && m_activePsiphonRegion == index &&
                !m_regionPingInProgress && m_autoPingedRegion != index) {
                m_autoPingedRegion = index;
                pingRegionRow(index);
            }
        });
    }
    if (m_proxyApplied && m_appliedProxyPort != RegionCatalog::kPsiphonSocksPort)
        applyProxy(true);
    updateStatus();
    return m_proc->psiphonRunning();
}

void AppController::pingRegionRow(int row)
{
    if (row < 0 || row >= RegionCatalog::count())
        return;
    if (!m_proc->xrayRunning()) {
        appendLog(trText("Connect Xray first."));
        return;
    }
    if (m_regionPingInProgress) {
        appendLog(trText("Ping test already in progress."));
        return;
    }
    m_regionPingInProgress = true;
    m_regionPingTarget = row;
    if (row >= m_regionPingTexts.size()) {
        m_regionPingTexts.resize(RegionCatalog::count());
        m_regionPingColors.resize(RegionCatalog::count());
    }
    m_regionPingTexts[row] = trText("Pinging…");
    m_regionPingColors[row] = QStringLiteral("#2563eb");
    emit uiStateChanged();
    m_regionPingRestore = m_proc->psiphonRunning() ? m_activePsiphonRegion : -1;
    appendLog(trText("Testing country %1 ...").arg(RegionCatalog::codeAt(row)));

    m_regionRow = row;
    bool justStarted = false;
    if (row != m_activePsiphonRegion || !m_proc->psiphonRunning()) {
        justStarted = true;
        if (!startPsiphonForRegion(row)) {
            m_regionPingInProgress = false;
            m_regionPingTarget = -1;
            m_regionPingRestore = -1;
            return;
        }
    }
    auto doRequest = [this]() {
        m_regionPingTimer.start();
        QNetworkRequest req(QUrl(QStringLiteral("https://www.cloudflare.com/cdn-cgi/trace")));
        req.setTransferTimeout(kRegionPingTimeoutMs);
        m_net->get(req);
    };
    if (justStarted) {
        QTimer::singleShot(12000, this, [this, doRequest]() {
            if (m_regionPingInProgress)
                doRequest();
        });
    } else {
        doRequest();
    }
}

void AppController::onRegionPingFinished(QNetworkReply *reply)
{
    const qint64 ms = m_regionPingTimer.elapsed();
    const bool ok = reply->error() == QNetworkReply::NoError;
    const bool timedOut = !ok && (reply->error() == QNetworkReply::TimeoutError || ms >= kRegionPingTimeoutMs);
    reply->deleteLater();
    const int row = m_regionPingTarget;
    if (row >= 0 && row < RegionCatalog::count()) {
        const QString result = ok ? trText("%1 ms").arg(ms)
                                  : (timedOut ? trText("Timeout") : trText("Failed"));
        if (row >= m_regionPingTexts.size()) {
            m_regionPingTexts.resize(RegionCatalog::count());
            m_regionPingColors.resize(RegionCatalog::count());
        }
        m_regionPingTexts[row] = result;
        m_regionPingColors[row] = (ok ? pingColorForMs(ms) : QColor(220, 38, 38)).name();
        emit uiStateChanged();
        appendLog(trText("Ping country %1: %2")
                      .arg(RegionCatalog::codeAt(row), result));
    }
    m_regionPingInProgress = false;
    if (!ok && row == m_autoPingedRegion)
        m_autoPingedRegion = -1;
    const int restore = m_regionPingRestore;
    m_regionPingTarget = -1;
    m_regionPingRestore = -1;
    if (restore >= 0 && restore != row && m_proc->psiphonRunning()) {
        m_regionRow = restore;
        startPsiphonForRegion(restore);
    }
    updateStatus();
}

void AppController::onPsiphonSwitchChanged(bool on)
{
    m_usePsiphon = on;
    m_wantPsiphon = on;
    m_settings.setUsePsiphon(on);
    if (on) {
        appendLog(trText("Psiphon on — pick a country."));
        if (m_proc->xrayRunning())
            startPsiphonForRegion(currentRegionRow());
    } else {
        m_psiphonConnecting = false;
        m_proc->stopPsiphon();
        m_activePsiphonRegion = -1;
        m_autoPingedRegion = -1;
        applyTunSelector(true); // TUN traffic back to the engine directly
        if (m_proxyApplied)
            applyProxy(true);
        appendLog(trText("Psiphon off — direct engine output."));
    }
    updateStatus();
}

void AppController::updateStatus()
{
    const bool runningNow = isRunning();
    if (runningNow && !m_sessionActive)
        beginSession();
    else if (!runningNow && m_sessionActive)
        endSession();
    if (m_proc->psiphonRunning())
        m_wantPsiphon = m_usePsiphon;
    // Watchdog: if the user asked for a live session but a part (engine,
    // Psiphon tunnel, TUN pre-core) died minutes later, restart it instead
    // of leaving traffic blackholed or leaking outside the tunnel while
    // the UI still claims "connected". Requires the gap to persist across
    // two polls so intentional restarts (region/config switch) don't race.
    if (m_wantConnected && !m_tunTransition && !m_watchdogCooling) {
        const bool eng = m_proc->xrayRunning();
        const bool psi = m_proc->psiphonRunning();
        const bool tun = m_proc->tunRunning();
        const bool missing = !eng || (m_wantPsiphon && !psi) || (m_tun->mode() && eng && !tun);
        m_watchdogMisses = missing ? m_watchdogMisses + 1 : 0;
        if (m_watchdogMisses >= 2) {
            m_watchdogMisses = 0;
            m_watchdogCooling = true;
            QTimer::singleShot(5000, this, [this]() { m_watchdogCooling = false; });
            restartDroppedParts();
        }
    } else {
        m_watchdogMisses = 0;
    }
    const bool xrayRunning = m_proc->xrayRunning();
    const bool psiphonRunning = m_proc->psiphonRunning();
    if (!psiphonRunning)
        m_activePsiphonRegion = -1;
    const QString key = QStringList{
                            QString::number(xrayRunning ? 1 : 0), QString::number(psiphonRunning ? 1 : 0),
                            QString::number(m_proxyApplied ? 1 : 0), QString::number(m_appliedProxyPort),
                            QString::number(m_activePsiphonRegion), QString::number(currentRegionRow()),
                            QString::number(selectedFlatIndex()), m_engineName,
                            languageToString(m_lang), QString::number(m_usePsiphon ? 1 : 0),
                            QString::number(m_useSystemProxy ? 1 : 0),
                            QString::number(m_tun->mode() ? 1 : 0),
                            QString::number(m_proc->tunRunning() ? 1 : 0),
                            QString::number(m_psiphonConnecting ? 1 : 0), m_tun->engine()}
                            .join(QLatin1Char('|'));
    if (key != m_lastUiStateKey) {
        m_lastUiStateKey = key;
        refreshTray(); // the key covers running/psiphon/language changes
        emit uiStateChanged();
    }
}

void AppController::beginSession()
{
    m_sessionActive = true;
    m_sessionStartMs = QDateTime::currentMSecsSinceEpoch();
    m_lastSampleMs = m_sessionStartMs;
    m_downTotal = 0;
    m_upTotal = 0;
    m_downRate = 0.0;
    m_upRate = 0.0;
    m_lastProcBytes.clear();
    m_lastXrayDown = 0;
    m_lastXrayUp = 0;
    m_samplePrimed = false;
    m_trafficTimer->start();
    sampleTraffic();
    emit trafficChanged();
}

void AppController::endSession()
{
    m_sessionActive = false;
    m_trafficTimer->stop();
    emit trafficChanged();
}

void AppController::restartDroppedParts()
{
    appendLog(trText("Watchdog: restarting dropped connection parts..."));
    if (!m_proc->xrayRunning()) {
        QString binName;
        QStringList args;
        if (writeCoreConfig(binName, args)) {
            const QString bin = m_proc->findBinary(binName);
            if (!bin.isEmpty())
                m_proc->startEngine(bin, args);
        }
    }
    if (m_proc->xrayRunning() && m_wantPsiphon && !m_proc->psiphonRunning())
        startPsiphonForRegion(currentRegionRow());
    if (m_tun->mode() && m_proc->xrayRunning() && !m_proc->tunRunning())
        m_tun->startPreCore(m_usePsiphon && m_proc->psiphonRunning());
    updateStatus();
}

void AppController::sampleTraffic()
{
    if (!m_sessionActive || !m_trafficProc || m_trafficProc->state() == QProcess::Running)
        return;
    // Prefer the Xray StatsService counters (exact inbound traffic). The
    // engine binary is authoritative (m_engineName can be empty when the
    // TUN pre-core was adopted from a previous session); when that query
    // yields no counters we fall back to nettop in parseTrafficSample().
    const bool useXray = m_proc->engineIsXray() || m_engineName == QStringLiteral("xray")
                         || m_engineName.isEmpty();
    if (useXray) {
        const QString bin = m_proc->findBinary(QStringLiteral("xray"));
        if (!bin.isEmpty()) {
            m_sampleFromXray = true;
            m_trafficProc->start(bin, {QStringLiteral("api"), QStringLiteral("statsquery"),
                                       QStringLiteral("--server=127.0.0.1:%1").arg(RegionCatalog::kXrayApiPort),
                                       QStringLiteral("-pattern"), QStringLiteral("inbound>>>socks>>>")});
            return;
        }
    }
    startNettopSample();
}

void AppController::startNettopSample()
{
    m_sampleFromXray = false;
    m_samplePids.clear();
    for (qint64 pid : {m_proc->xrayPid(), m_proc->psiphonPid()}) {
        if (pid > 0)
            m_samplePids.insert(pid);
    }
    if (m_samplePids.isEmpty())
        return;
    QStringList args{QStringLiteral("-x"), QStringLiteral("-l"), QStringLiteral("1"), QStringLiteral("-P")};
    for (qint64 pid : m_samplePids)
        args << QStringLiteral("-p") << QString::number(pid);
    m_trafficProc->start(QStringLiteral("/usr/bin/nettop"), args);
}

// Xray path: StatsService JSON counters (cumulative since engine start).
// nettop path (sing-box): "<time> <name>.<pid> <bytes_in> <bytes_out> ..."
// cumulative per-process counters. Both accumulate positive deltas (an
// engine restart resets its counters, which then count from zero again).
void AppController::parseTrafficSample()
{
    if (!m_sessionActive || m_trafficProc->exitStatus() != QProcess::NormalExit)
        return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const double dt = static_cast<double>(now - m_lastSampleMs) / 1000.0;
    quint64 deltaIn = 0;
    quint64 deltaOut = 0;
    if (m_sampleFromXray) {
        const QJsonDocument doc = QJsonDocument::fromJson(m_trafficProc->readAllStandardOutput());
        bool found = false;
        for (const QJsonValue &v : doc.object().value(QStringLiteral("stat")).toArray()) {
            const QJsonObject o = v.toObject();
            const QString name = o.value(QStringLiteral("name")).toString();
            const quint64 cur = static_cast<quint64>(o.value(QStringLiteral("value")).toDouble());
            if (name == QStringLiteral("inbound>>>socks>>>traffic>>>downlink")) {
                deltaIn = cur >= m_lastXrayDown ? cur - m_lastXrayDown : cur;
                m_lastXrayDown = cur;
                found = true;
            } else if (name == QStringLiteral("inbound>>>socks>>>traffic>>>uplink")) {
                deltaOut = cur >= m_lastXrayUp ? cur - m_lastXrayUp : cur;
                m_lastXrayUp = cur;
                found = true;
            }
        }
        if (!found) {
            // No StatsService on that port (sing-box engine or not yet up):
            // fall back to nettop for this tick instead of staying at zero.
            startNettopSample();
            return;
        }
        if (!m_samplePrimed) { // first sample sets the baseline only
            m_samplePrimed = true;
            deltaIn = 0;
            deltaOut = 0;
        }
        m_downTotal += deltaIn;
        m_upTotal += deltaOut;
        if (dt > 0.1) {
            m_downRate = m_downRate * 0.5 + static_cast<double>(deltaIn) / dt * 0.5;
            m_upRate = m_upRate * 0.5 + static_cast<double>(deltaOut) / dt * 0.5;
        }
        m_lastSampleMs = now;
        emit trafficChanged();
        return;
    }
    const QStringList lines = QString::fromUtf8(m_trafficProc->readAllStandardOutput()).split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const QStringList tok = line.simplified().split(QLatin1Char(' '));
        if (tok.size() < 4 || tok.at(0) == QStringLiteral("time"))
            continue;
        const int dot = tok.at(1).lastIndexOf(QLatin1Char('.'));
        if (dot < 0)
            continue;
        bool pidOk = false;
        const qint64 pid = tok.at(1).mid(dot + 1).toLongLong(&pidOk);
        if (!pidOk || !m_samplePids.contains(pid))
            continue;
        bool inOk = false;
        bool outOk = false;
        const quint64 curIn = tok.at(2).toULongLong(&inOk);
        const quint64 curOut = tok.at(3).toULongLong(&outOk);
        if (!inOk || !outOk)
            continue;
        const auto last = m_lastProcBytes.value(pid, {0, 0});
        deltaIn += curIn >= last.first ? curIn - last.first : curIn;
        deltaOut += curOut >= last.second ? curOut - last.second : curOut;
        m_lastProcBytes[pid] = {curIn, curOut};
    }
    if (!m_samplePrimed) { // first sample sets the baseline only
        m_samplePrimed = true;
        deltaIn = 0;
        deltaOut = 0;
    }
    m_downTotal += deltaIn;
    m_upTotal += deltaOut;
    if (dt > 0.1) {
        const double instDown = static_cast<double>(deltaIn) / dt;
        const double instUp = static_cast<double>(deltaOut) / dt;
        m_downRate = m_downRate * 0.5 + instDown * 0.5;
        m_upRate = m_upRate * 0.5 + instUp * 0.5;
    }
    m_lastSampleMs = now;
    emit trafficChanged();
}

void AppController::appendLog(const QString &text)
{
    if (text.isEmpty())
        return;
    m_logText += text + QLatin1Char('\n');
    emit logChanged();
}

void AppController::clearLog()
{
    m_logText.clear();
    emit logChanged();
}

void AppController::pingSelected()
{
    const int row = selectedFlatIndex();
    if (row < 0 || row >= m_library->links().size()) {
        appendLog(trText("Select a config from the list first."));
        return;
    }
    m_pinger->pingRow(row);
}

void AppController::pingAll()
{
    if (m_library->links().isEmpty()) {
        appendLog(trText("The config list is empty."));
        return;
    }
    m_pinger->pingAll(m_library->links().size());
}

void AppController::setConfigPingText(int row, const QString &text, const QColor &color)
{
    Q_UNUSED(color); // color is derived for QML in configRows()
    m_library->setPingSuffix(row, text);
    // The QML model is configRows (NOTIFY uiStateChanged): without this the
    // per-row ping text is computed but never shown in the QML ping column.
    emit uiStateChanged();
}

void AppController::markConfigPingResult(int row, const QString &result, bool timedOut, bool ok, qint64 ms)
{
    Q_UNUSED(timedOut);
    setConfigPingText(row, result, ok ? pingColorForMs(ms) : QColor(220, 38, 38));
    appendLog(trText("Ping %1: %2").arg(row + 1).arg(result));
}

bool AppController::buildPingEngineConfig(int row, QString &binaryPath, QStringList &args)
{
    if (row < 0 || row >= m_library->links().size())
        return false;
    const QString payload = m_library->links().at(row);
    QJsonObject outbound;
    CoreEngine engine = CoreEngine::Xray;
    QString err;
    const bool ok = payload.trimmed().startsWith(QLatin1Char('{'))
        ? LinkConverter::outboundFromJsonText(payload, engine, outbound, err)
        : LinkConverter::buildOutbound(payload, engine, outbound, err);
    if (!ok) {
        appendLog(trText("Ping %1: %2").arg(row + 1).arg(err));
        return false;
    }
    if (m_tun->mode())
        m_tun->injectBind(outbound, engine);
    const bool sing = engine == CoreEngine::SingBox;
    const QJsonObject cfg = sing ? SingBoxConfigBuilder::build(outbound, PingManager::kPort)
                                 : XrayConfigBuilder::build(outbound, PingManager::kPort);
    const QString cfgPath = supportDir() + (sing ? QStringLiteral("/ping-singbox-config.json")
                                                  : QStringLiteral("/ping-xray-config.json"));
    {
        QFile f(cfgPath);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return false;
        f.write(QJsonDocument(cfg).toJson(QJsonDocument::Indented));
    }
    const QString binName = sing ? QStringLiteral("sing-box") : QStringLiteral("xray");
    const QString bin = m_proc->findBinary(binName);
    if (bin.isEmpty()) {
        appendLog(trText("Ping test engine binary (%1) not found.").arg(binName));
        return false;
    }
    binaryPath = bin;
    args = sing ? QStringList{QStringLiteral("run"), QStringLiteral("-c"), cfgPath}
                : QStringList{QStringLiteral("run"), QStringLiteral("-config"), cfgPath};
    return true;
}

void AppController::onPingRowStarted(int row)
{
    setConfigPingText(row, trText("Pinging…"), QColor(QStringLiteral("#2563eb")));
}

void AppController::onPingRowFinished(int row, bool ok, bool timedOut, qint64 ms)
{
    const QString result = ok ? trText("%1 ms").arg(ms)
                              : (timedOut ? trText("Timeout") : trText("Failed"));
    markConfigPingResult(row, result, !ok && timedOut, ok, ms);
}

void AppController::deleteConfigAtFlat(int flat)
{
    if (flat < 0 || flat >= m_library->links().size())
        return;
    const int prevFlat = selectedFlatIndex();
    if (!m_library->removeConfigAtFlat(flat))
        return;

    m_suppressConfigRestart = true;
    m_library->rebuild(-1);
    m_suppressConfigRestart = false;
    m_library->persist();

    const int newCount = m_library->links().size();
    if (newCount == 0) {
        saveAllSettings();
        m_proc->stopAll();
        appendLog(trText("Config deleted."));
        updateStatus();
        return;
    }
    const int target = qMax(0, qMin(prevFlat, newCount - 1));
    m_library->setSelectedFlat(target);
    onConfigChanged();
    saveAllSettings();
    appendLog(trText("Config deleted."));
    updateStatus();
}

void AppController::deleteSubscriptionGroup(int entryIndex)
{
    if (entryIndex < 0 || entryIndex >= m_library->entries().size())
        return;
    const int prevFlat = selectedFlatIndex();
    const int groupStart = m_library->flatStartForEntry(entryIndex);
    const int groupCount = m_library->entries().at(entryIndex).links.size();
    if (!m_library->removeEntry(entryIndex))
        return;

    m_suppressConfigRestart = true;
    m_library->rebuild(-1);
    m_suppressConfigRestart = false;
    m_library->persist();

    const int newCount = m_library->links().size();
    if (newCount == 0) {
        saveAllSettings();
        m_proc->stopAll();
        appendLog(trText("Subscription deleted."));
        updateStatus();
        return;
    }
    int targetFlat = -1;
    if (prevFlat < groupStart)
        targetFlat = prevFlat;
    else if (prevFlat < groupStart + groupCount)
        targetFlat = qMin(groupStart, newCount - 1);
    else
        targetFlat = prevFlat - groupCount;
    targetFlat = qMax(0, targetFlat);
    m_library->setSelectedFlat(targetFlat);
    onConfigChanged();
    saveAllSettings();
    appendLog(trText("Subscription deleted."));
    updateStatus();
}

void AppController::startSubscriptionFetch(const QString &urlText)
{
    const QUrl url(urlText);
    if (!url.isValid() || url.scheme().isEmpty()) {
        emit errorOccurred(trText("Please enter a valid subscription URL."));
        return;
    }
    m_pendingSubUrl = urlText;
    m_lastSubscriptionUrl = urlText;
    m_settings.setSubscriptionUrl(urlText);
    appendLog(trText("Fetching subscription from server..."));
    m_subMgr->fetch(url);
}

void AppController::onLinksReady(const QStringList &links)
{
    const int prevFlat = selectedFlatIndex();
    const QString prevPayload =
        (prevFlat >= 0 && prevFlat < m_library->links().size()) ? m_library->links().at(prevFlat) : QString();
    const bool isUpdate = m_pendingUpdateEntry >= 0 && m_pendingUpdateEntry < m_library->entries().size();
    if (isUpdate) {
        m_library->replaceEntryLinks(m_pendingUpdateEntry, links);
    } else {
        LibraryManager::Entry e;
        e.isSubscription = true;
        e.url = m_pendingSubUrl;
        e.links = links;
        m_library->appendEntry(e);
    }
    m_pendingUpdateEntry = -1;
    m_pendingSubUrl.clear();

    m_suppressConfigRestart = true;
    m_library->rebuild(-1);
    int target = prevPayload.isEmpty() ? -1 : m_library->links().indexOf(prevPayload);
    const bool contentChanged = !prevPayload.isEmpty() && target < 0;
    if (target < 0 && !m_library->links().isEmpty())
        target = qMin(qMax(prevFlat, 0), m_library->links().size() - 1);
    if (target >= 0 && target < m_library->links().size())
        m_library->setSelectedFlat(target);
    m_suppressConfigRestart = false;
    saveAllSettings();

    if (isUpdate)
        appendLog(trText("Subscription updated: %1 configs.").arg(links.size()));
    else
        appendLog(trText("%1 configs received from subscription and saved.").arg(links.size()));

    if (contentChanged && (m_proc->xrayRunning() || m_proc->psiphonRunning()))
        onConfigChanged();
}

void AppController::onFetchFailed(const QString &message)
{
    m_pendingSubUrl.clear();
    m_pendingUpdateEntry = -1;
    emit errorOccurred(message); // QML error dialog (widget window is hidden)
    appendLog(trText("Subscription fetch failed: %1").arg(message));
}

void AppController::onConnectedRegion(const QString &code)
{
    appendLog(trText("✅ Psiphon connected — egress country: %1")
                  .arg(code));
    if (m_psiphonConnecting) {
        m_psiphonConnecting = false;
        updateStatus();
    }
    if (!m_usePsiphon || m_regionPingInProgress)
        return;
    const int active = m_activePsiphonRegion;
    if (active < 0 || active == m_autoPingedRegion)
        return;
    if (RegionCatalog::codeAt(active) != code)
        return;
    m_autoPingedRegion = active;
    pingRegionRow(active);
}

void AppController::onConfigChanged()
{
    const int index = selectedFlatIndex();
    m_settings.setSelectedConfigIndex(index);
    // Notify QML immediately: returning before updateStatus() left the
    // selection highlight stale until the 1s poll (the key includes the
    // selected index, so this emits exactly when the selection changed).
    updateStatus();
    if (m_suppressConfigRestart || index < 0)
        return;
    if (!m_proc->xrayRunning() && !m_proc->psiphonRunning())
        return;

    appendLog(trText("Engine config changed — applying new config..."));
    QString binName;
    QStringList args;
    if (!writeCoreConfig(binName, args)) {
        appendLog(trText("Failed to apply the new config."));
        return;
    }
    const QString bin = m_proc->findBinary(binName);
    if (bin.isEmpty()) {
        appendLog(trText("Engine binary (%1) not found.").arg(binName));
        return;
    }
    m_proc->restartEngine(bin, args);
    appendLog(trText("Engine restarted with the new config."));

    // Re-establish Psiphon tunnels through the new outbound as well.
    if (m_proc->psiphonRunning()) {
        const int ridx = currentRegionRow();
        const QString psiphonBin = m_proc->findBinary(QStringLiteral("psiphon-tunnel-core"));
        if (!psiphonBin.isEmpty()) {
            const QString base = regionDir(ridx);
            QDir().mkpath(base);
            const QString pcfg = base + QStringLiteral("/psiphon.config");
            if (writePsiphonConfigFile(ridx, pcfg))
                m_proc->restartPsiphon(psiphonBin, pcfg, base);
        }
    }
    updateStatus();
}

bool AppController::writeCoreConfig(QString &binaryName, QStringList &args)
{
    const int idx = selectedFlatIndex();
    if (idx < 0 || idx >= m_library->links().size()) {
        // Errors go through errorOccurred (the QML error dialog).
        emit errorOccurred(trText("Use the Add button first to add a subscription or a single config."));
        return false;
    }

    const QString payload = m_library->links().at(idx);
    QJsonObject outbound;
    CoreEngine engine = CoreEngine::Xray;
    QString err;
    const bool ok = payload.trimmed().startsWith(QLatin1Char('{'))
        ? LinkConverter::outboundFromJsonText(payload, engine, outbound, err)
        : LinkConverter::buildOutbound(payload, engine, outbound, err);
    if (!ok) {
        emit errorOccurred(err);
        return false;
    }
    if (m_tun->mode())
        m_tun->injectBind(outbound, engine);

    const bool sing = engine == CoreEngine::SingBox;
    const QString path = supportDir() + (sing ? QStringLiteral("/singbox-config.json")
                                              : QStringLiteral("/xray-config.json"));
    const QJsonObject cfg = sing ? SingBoxConfigBuilder::build(outbound, RegionCatalog::kXraySocksPort)
                                 : XrayConfigBuilder::build(outbound, RegionCatalog::kXraySocksPort, true);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        emit errorOccurred(trText("Cannot write engine config"));
        return false;
    }
    f.write(QJsonDocument(cfg).toJson(QJsonDocument::Indented));

    binaryName = sing ? QStringLiteral("sing-box") : QStringLiteral("xray");
    m_engineName = binaryName;
    args = sing ? QStringList{QStringLiteral("run"), QStringLiteral("-c"), path}
                : QStringList{QStringLiteral("run"), QStringLiteral("-config"), path};
    return true;
}

bool AppController::writePsiphonConfigFile(int regionIndex, const QString &path)
{
    const QString base = regionDir(regionIndex);
    const QString dataDir = base + QStringLiteral("/data");
    QDir().mkpath(dataDir);
    const QJsonObject cfg = PsiphonConfigBuilder::build(regionIndex, RegionCatalog::kXraySocksPort, dataDir);

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    f.write(QJsonDocument(cfg).toJson(QJsonDocument::Indented));
    return true;
}

void AppController::applyTunSelector(bool restartTun2Proxy)
{
    const bool psiphonActive = m_usePsiphon && m_proc->psiphonRunning();
    if (m_tun->engine() == QStringLiteral("tun2proxy")) {
        // No runtime selector in tun2proxy: restart it aimed at the current
        // upstream (engine SOCKS vs Psiphon SOCKS).
        if (restartTun2Proxy && !m_tunTransition && m_proc->tunRunning()) {
            m_tunTransition = true;
            m_tun->stopPreCore();
            m_tun->startPreCore(psiphonActive);
            m_tunTransition = false;
        }
        return;
    }
    m_tun->applySelector(psiphonActive);
}

void AppController::setTunEngine(const QString &engine)
{
    const QString normalized = (engine == QStringLiteral("tun2proxy")) ? engine : QStringLiteral("singbox");
    if (m_tun->engine() == normalized || m_tunTransition)
        return;
    const QString old = m_tun->engine();
    m_tun->setEngine(normalized);
    m_settings.setTunEngine(normalized);
    appendLog(trText("Tunnel engine: %1").arg(normalized));
    if (m_proc->tunRunning()) {
        m_tunTransition = true;
        m_tun->stopPreCore();
        if (!m_tun->startPreCore(m_usePsiphon && m_proc->psiphonRunning())) {
            m_tun->setEngine(old);
            m_settings.setTunEngine(old);
            m_tun->startPreCore(m_usePsiphon && m_proc->psiphonRunning());
        }
        m_tunTransition = false;
    }
    updateStatus();
    emit uiStateChanged();
}

void AppController::setTunMode(bool on)
{
    if (m_tun->mode() == on || m_tunTransition)
        return;
    m_tunTransition = true;
    m_tun->setMode(on);
    m_settings.setTunMode(on);
    if (on) {
        appendLog(trText("TUN mode on."));
        if (m_proc->xrayRunning() && !m_proc->tunRunning()) {
            // Live switch: the running engine was started without the TUN
            // interface bind, so its egress would loop through the utun.
            // Rewrite its config (writeCoreConfig injects the bind while
            // TUN mode is on) and restart it — and Psiphon behind it — first.
            QString binName;
            QStringList args;
            bool restarted = false;
            if (writeCoreConfig(binName, args)) {
                const QString bin = m_proc->findBinary(binName);
                if (bin.isEmpty()) {
                    emit errorOccurred(trText("Engine binary (%1) not found.").arg(binName));
                } else {
                    m_proc->restartEngine(bin, args);
                    restarted = m_proc->xrayRunning();
                    if (restarted && m_proc->psiphonRunning()) {
                        const int ridx = currentRegionRow();
                        const QString psiphonBin = m_proc->findBinary(QStringLiteral("psiphon-tunnel-core"));
                        if (!psiphonBin.isEmpty()) {
                            const QString base = regionDir(ridx);
                            QDir().mkpath(base);
                            const QString pcfg = base + QStringLiteral("/psiphon.config");
                            if (writePsiphonConfigFile(ridx, pcfg))
                                m_proc->restartPsiphon(psiphonBin, pcfg, base);
                        }
                    }
                }
            }
            if (!restarted || !m_tun->startPreCore(m_usePsiphon && m_proc->psiphonRunning())) {
                // Roll back: never leave the user on a direct connection
                // with the system proxy removed and no tunnel.
                m_tun->setMode(false);
                m_settings.setTunMode(false);
                if (m_proc->tunRunning())
                    m_tun->stopPreCore();
                if (m_useSystemProxy && m_proc->xrayRunning() && !m_proxyApplied)
                    applyProxy(true);
                emit errorOccurred(trText("Failed to enable TUN; reverted to system proxy."));
            }
        }
    } else {
        appendLog(trText("TUN mode off."));
        if (m_proc->tunRunning())
            m_tun->stopPreCore();
        m_tun->cleanupAfterStop();
    }
    m_tunTransition = false;
    updateStatus();
    emit uiStateChanged();
}

void AppController::setSystemProxyMode(bool on)
{
    if (m_useSystemProxy == on)
        return;
    m_useSystemProxy = on;
    m_settings.setSystemProxyMode(on);
    if (on) {
        if (m_proc->xrayRunning())
            applyProxy(true);
    } else if (m_proxyApplied) {
        applyProxy(false);
    }
    updateStatus();
}

void AppController::startAll()
{
    if (m_proc->xrayRunning() || m_proc->psiphonRunning()) {
        appendLog(trText("Already running."));
        return;
    }
    QString coreBinName;
    QStringList coreArgs;
    if (!writeCoreConfig(coreBinName, coreArgs))
        return;

    const QString coreBin = m_proc->findBinary(coreBinName);
    if (coreBin.isEmpty()) {
        emit errorOccurred(trText("The engine (%1) binary is missing from the app Resources folder.").arg(coreBinName));
        return;
    }

    appendLog(trText("Starting engine (%1) on port %2...")
                  .arg(coreBinName, QString::number(RegionCatalog::kXraySocksPort)));
    if (!m_proc->startEngine(coreBin, coreArgs)) {
        emit errorOccurred(trText("Engine failed to start"));
        return;
    }

    if (m_tun->mode() && !m_tun->startPreCore(m_usePsiphon && m_proc->psiphonRunning())) {
        appendLog(trText("Connection aborted without TUN; engine stopped."));
        m_proc->stopAll();
        updateStatus();
        return;
    }

    // Reconnect Psiphon to the previously selected region when it was on
    // before Disconnect (usePsiphon is persisted); the user no longer has
    // to re-pick the region after every reconnect.
    if (m_usePsiphon && currentRegionRow() >= 0)
        startPsiphonForRegion(currentRegionRow());

    appendLog(trText("Engine connected — now pick a Psiphon country from the list."));
    updateStatus();
}

void AppController::stopAll()
{
    m_proc->stopAll();
    updateStatus();
}

void AppController::applyProxy(bool enable)
{
    QString err;
    const bool ok = enable ? SystemProxy::apply(currentProxyPort(), err) : SystemProxy::remove(err);
    if (ok) {
        m_proxyApplied = enable;
        m_appliedProxyPort = enable ? currentProxyPort() : -1;
        appendLog(enable ? trText("System proxy on (Wi-Fi → 127.0.0.1:%1)")
                               .arg(currentProxyPort())
                         : trText("System proxy removed"));
    } else {
        appendLog(trText("System proxy error: %1").arg(err));
    }
    updateStatus();
}

void AppController::toggleConnection()
{
    if (m_tunTransition)
        return; // elevated TUN start/stop in progress (waits pump events)
    if (m_psiphonConnecting)
        return; // tunnel handshake in progress: ignore toggle spam until it settles
    m_tunTransition = true;
    if (m_proc->xrayRunning() || m_proc->psiphonRunning()) {
        m_wantConnected = false;
        appendLog(trText("Disconnecting..."));
        // Disconnecting also turns the TUN switch off (persisted), so the
        // next Connect starts in system-proxy mode instead of silently
        // re-enabling the tunnel.
        if (m_tun->mode()) {
            m_tun->setMode(false);
            m_settings.setTunMode(false);
        }
        m_psiphonConnecting = false;
        m_proc->stopAll();
        QFile::remove(supportDir() + QStringLiteral("/tun.pid"));
        m_tun->cleanupAfterStop();
        m_activePsiphonRegion = -1;
        if (m_proxyApplied)
            applyProxy(false);
            updateStatus();
        m_tunTransition = false;
        return;
    }
    startAll();
    // System proxy is independent of TUN: apply it whenever its switch is
    // on (both may run at the same time; TUN captures all traffic anyway).
    if (m_useSystemProxy && m_proc->xrayRunning())
        applyProxy(true);
    m_wantConnected = isRunning();
    updateStatus();
    m_tunTransition = false;
}

// ---------------- QML-facing API ----------------

QVariantList AppController::configRows() const
{
    QVariantList rows;
    int flat = 0;
    for (int e = 0; e < m_library->entries().size(); ++e) {
        const LibraryManager::Entry &entry = m_library->entries().at(e);
        if (entry.isSubscription) {
            const QString host = QUrl(entry.url).host();
            const QString title = host.isEmpty()
                ? trText("Subscription")
                : QStringLiteral("🌐 %1 (%2)").arg(host, QString::number(entry.links.size()));
            QVariantMap g;
            g.insert(QStringLiteral("name"), title);
            g.insert(QStringLiteral("isGroup"), true);
            g.insert(QStringLiteral("flatIndex"), -1);
            g.insert(QStringLiteral("entryIndex"), e);
            g.insert(QStringLiteral("pingText"), QString());
            g.insert(QStringLiteral("pingColor"), QStringLiteral("#9ca3af"));
            g.insert(QStringLiteral("pingTimeout"), false);
            g.insert(QStringLiteral("selected"), false);
            const bool collapsed = m_library->isCollapsed(entry);
            g.insert(QStringLiteral("collapsed"), collapsed);
            rows.append(g);
            for (const QString &link : entry.links) {
                QVariantMap m;
                const QString suffix = flat < m_library->pingSuffixes().size() ? m_library->pingSuffixes().at(flat) : QString();
                m.insert(QStringLiteral("name"), displayNameForEntry(link));
                m.insert(QStringLiteral("isGroup"), false);
                m.insert(QStringLiteral("collapsed"), false);
                m.insert(QStringLiteral("flatIndex"), flat);
                m.insert(QStringLiteral("entryIndex"), e);
                m.insert(QStringLiteral("pingText"), suffix);
                m.insert(QStringLiteral("pingTimeout"), suffix.contains(trText("Timeout")));
                QString col = QStringLiteral("#9ca3af");
                if (suffix == trText("Pinging…")) {
                    col = QStringLiteral("#2563eb");
                } else if (suffix.contains(trText("Timeout"))) {
                    col = QStringLiteral("#dc2626");
                } else {
                    bool okNum = false;
                    const qint64 parsed = suffix.split(QLatin1Char(' ')).first().toLongLong(&okNum);
                    if (okNum)
                        col = pingColorForMs(parsed).name();
                }
                m.insert(QStringLiteral("pingColor"), col);
                m.insert(QStringLiteral("selected"), flat == selectedFlatIndex());
                if (!collapsed)
                    rows.append(m);
                ++flat;
            }
        } else {
            QVariantMap m;
            const QString suffix = flat < m_library->pingSuffixes().size() ? m_library->pingSuffixes().at(flat) : QString();
            m.insert(QStringLiteral("name"), displayNameForEntry(entry.payload));
            m.insert(QStringLiteral("isGroup"), false);
            m.insert(QStringLiteral("collapsed"), false);
            m.insert(QStringLiteral("flatIndex"), flat);
            m.insert(QStringLiteral("entryIndex"), e);
            m.insert(QStringLiteral("pingText"), suffix);
            m.insert(QStringLiteral("pingTimeout"), suffix.contains(trText("Timeout")));
            QString col = QStringLiteral("#9ca3af");
            if (suffix == trText("Pinging…")) {
                col = QStringLiteral("#2563eb");
            } else if (suffix.contains(trText("Timeout"))) {
                col = QStringLiteral("#dc2626");
            } else {
                bool okNum = false;
                const qint64 parsed = suffix.split(QLatin1Char(' ')).first().toLongLong(&okNum);
                if (okNum)
                    col = pingColorForMs(parsed).name();
            }
            m.insert(QStringLiteral("pingColor"), col);
            m.insert(QStringLiteral("selected"), flat == selectedFlatIndex());
            rows.append(m);
            ++flat;
        }
    }
    return rows;
}

QVariantList AppController::regionRows() const
{
    QVariantList rows;
    const int cur = currentRegionRow();
    for (int i = 0; i < RegionCatalog::count(); ++i) {
        QVariantMap m;
        m.insert(QStringLiteral("index"), i);
        m.insert(QStringLiteral("code"), RegionCatalog::codeAt(i));
        m.insert(QStringLiteral("name"), QCoreApplication::translate(
                                            "AppController", RegionCatalog::nameAt(i).toUtf8().constData()));
        m.insert(QStringLiteral("flag"), RegionCatalog::flagAt(i));
        m.insert(QStringLiteral("pingText"), i < m_regionPingTexts.size() ? m_regionPingTexts.at(i) : QString());
        m.insert(QStringLiteral("pingColor"),
                 i < m_regionPingColors.size() && !m_regionPingColors.at(i).isEmpty()
                     ? m_regionPingColors.at(i)
                     : QStringLiteral("#9ca3af"));
        m.insert(QStringLiteral("pingTimeout"),
                 i < m_regionPingTexts.size() &&
                     m_regionPingTexts.at(i).contains(trText("Timeout")));
        m.insert(QStringLiteral("active"), i == m_activePsiphonRegion);
        m.insert(QStringLiteral("selected"), i == cur);
        rows.append(m);
    }
    return rows;
}

void AppController::dockReopen()
{
    if (!m_quitting)
        showQmlWindow();
}

void AppController::showQmlWindow()
{
    if (m_qmlWindow) {
        m_qmlWindow->show();
        m_qmlWindow->raise();
        m_qmlWindow->requestActivate();
    }
}

void AppController::fetchSubscriptionUrl(const QString &url)
{
    startSubscriptionFetch(url);
}

bool AppController::addSingleConfigText(const QString &textIn)
{
    const QString text = textIn.trimmed();
    if (text.isEmpty()) {
        emit errorOccurred(trText("Paste a URI link or a config JSON here."));
        return false;
    }
    QString payload;
    {
        QJsonObject probe;
        CoreEngine engine = CoreEngine::Xray;
        QString err;
        bool ok = false;
        if (text.startsWith(QLatin1Char('{'))) {
            payload = text;
            ok = LinkConverter::outboundFromJsonText(payload, engine, probe, err);
        } else {
            payload = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts).first().trimmed();
            ok = LinkConverter::buildOutbound(payload, engine, probe, err);
        }
        if (!ok) {
            emit errorOccurred(err);
            return false;
        }
    }
    const int newFlat = m_library->links().size();
    LibraryManager::Entry e;
    e.isSubscription = false;
    e.payload = payload;
    m_library->appendEntry(e);
    m_suppressConfigRestart = true;
    m_library->rebuild(newFlat);
    m_suppressConfigRestart = false;
    m_library->setSelectedFlat(newFlat);
    onConfigChanged();
    saveAllSettings();
    appendLog(trText("Single config added."));
    updateStatus();
    return true;
}

void AppController::selectConfig(int flatIndex)
{
    if (flatIndex >= 0 && flatIndex < m_library->links().size()) {
        m_library->setSelectedFlat(flatIndex);
        onConfigChanged();
    }
}

void AppController::pingConfig(int flatIndex)
{
    if (flatIndex < 0 || flatIndex >= m_library->links().size())
        return;
    m_pinger->pingRow(flatIndex);
}

void AppController::pingAllConfigs()
{
    pingAll();
}

void AppController::deleteConfig(int flatIndex)
{
    deleteConfigAtFlat(flatIndex);
}

void AppController::deleteSubscriptionEntry(int entryIndex)
{
    deleteSubscriptionGroup(entryIndex);
}

void AppController::toggleGroup(int entryIndex)
{
    m_library->toggleCollapsed(entryIndex);
    emit uiStateChanged();
}

void AppController::updateSubscriptionEntry(int entryIndex)
{
    if (entryIndex < 0 || entryIndex >= m_library->entries().size() || !m_library->entries().at(entryIndex).isSubscription)
        return;
    m_pendingUpdateEntry = entryIndex;
    startSubscriptionFetch(m_library->entries().at(entryIndex).url);
}

void AppController::toggleConnect()
{
    toggleConnection();
}

void AppController::setUsePsiphon(bool on)
{
    onPsiphonSwitchChanged(on);
}

void AppController::selectRegion(int index)
{
    if (m_psiphonConnecting)
        return; // handshake in progress: ignore region-switch spam
    if (index >= 0 && index < RegionCatalog::count()) {
        m_regionRow = index;
        onRegionChanged(index);
    }
}

void AppController::pingRegion(int index)
{
    pingRegionRow(index);
}

void AppController::setLanguageByCode(const QString &code)
{
    setLanguage(code == QStringLiteral("en") ? AppLanguage::En : AppLanguage::Fa);
}

void AppController::quitCompletely()
{
    quitApp();
}
