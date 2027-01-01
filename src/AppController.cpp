#include "AppController.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include <memory>

#include "DockReopen.h"
#include "EngineConfigService.h"
#include "LibraryManager.h"
#include "LinkConverter.h"
#include "LogBuffer.h"
#include "PingManager.h"
#include "ProcessManager.h"
#include "PsiphonManager.h"
#include "SubscriptionManager.h"
#include "SystemProxy.h"
#include "TrafficMonitor.h"
#include "TrayManager.h"
#include "TunManager.h"
#include "WindowStateManager.h"

namespace {
QColor pingColorForMs(qint64 ms)
{
    return ms < 300 ? QColor(22, 163, 74) : (ms < 1000 ? QColor(217, 119, 6) : QColor(220, 38, 38));
}
} // namespace

void AppController::refreshToolVersions()
{
    m_xrayVersion.clear();
    m_singBoxVersion.clear();
    m_tun2ProxyVersion.clear();
    m_psiphonVersion.clear();
    emit toolVersionsChanged();
    queryToolVersion(QStringLiteral("xray"), {QStringLiteral("version")}, m_xrayVersion);
    queryToolVersion(QStringLiteral("sing-box"), {QStringLiteral("version")}, m_singBoxVersion);
    queryToolVersion(QStringLiteral("tun2proxy"), {QStringLiteral("--version")}, m_tun2ProxyVersion);
    queryPsiphonVersion();
}

void AppController::queryPsiphonVersion()
{
    // psiphon-tunnel-core's `--version` only prints labeled Build fields
    // (empty in local builds — no numeric release there). The exact build
    // identity is embedded in the binary as Go module build info
    // ("mod github.com/Psiphon-Labs/psiphon-tunnel-core vX.Y.Z" or the
    // pseudo-version v0.0.0-<commit date>-<hash> for untagged builds), so
    // scan the binary for that line: tagged builds show the plain number,
    // untagged ones show "<commit date> · <short hash>".
    const QString bin = m_proc ? m_proc->findBinary(QStringLiteral("psiphon-tunnel-core")) : QString();
    if (bin.isEmpty()) {
        m_psiphonVersion = trText("Not found");
        emit toolVersionsChanged();
        return;
    }
    QFile f(bin);
    if (f.open(QIODevice::ReadOnly)) {
        const QString text = QString::fromLatin1(f.readAll());
        const QRegularExpression re(
            QStringLiteral("Psiphon-Labs/psiphon-tunnel-core\\s+v(?:0\\.0\\.0-(\\d{4})(\\d{2})(\\d{2})\\d{6}-([0-9a-f]+)|(\\d+\\.\\d+\\.\\d+))"));
        const QRegularExpressionMatch m = re.match(text);
        if (m.hasMatch()) {
            m_psiphonVersion = !m.captured(5).isEmpty()
                                   ? m.captured(5)
                                   : QStringLiteral("%1-%2-%3 · %4")
                                         .arg(m.captured(1), m.captured(2), m.captured(3), m.captured(4).left(8));
            emit toolVersionsChanged();
            return;
        }
    }
    // Fallback: parse the Revision field of `--version` output when present.
    queryToolVersion(QStringLiteral("psiphon-tunnel-core"), {QStringLiteral("--version")}, m_psiphonVersion);
}

void AppController::queryToolVersion(const QString &binName, const QStringList &args, QString &dest)
{
    const QString bin = m_proc ? m_proc->findBinary(binName) : QString();
    if (bin.isEmpty()) {
        dest = trText("Not found");
        emit toolVersionsChanged();
        return;
    }
    auto *proc = new QProcess(this);
    prepareHiddenConsoleProcess(proc);
    const QPointer<QProcess> guard = proc;
    // Heap-flag: the settle connections outlive this stack frame.
    auto settled = std::make_shared<bool>(false);
    auto settle = [this, &dest, settled, guard](const QString &text) {
        if (*settled)
            return;
        *settled = true;
        dest = text;
        emit toolVersionsChanged();
        if (guard)
            guard->deleteLater();
    };
    connect(proc, &QProcess::finished, this, [this, proc, settle](int, QProcess::ExitStatus) {
        QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        if (out.isEmpty())
            out = QString::fromUtf8(proc->readAllStandardError()).trimmed();
        if (out.isEmpty()) {
            settle(trText("Unknown"));
            return;
        }
        // Show only the numeric version (e.g. "26.12.22"), not the whole
        // banner line ("Xray 26.12.22 (Xray, Penetrates Everything.) ...").
        const QRegularExpression numRe(QStringLiteral("(\\d+\\.\\d+\\.\\d+)"));
        const QRegularExpressionMatch num = numRe.match(out);
        settle(num.hasMatch() ? num.captured(1) : out.split(QLatin1Char('\n')).first().trimmed());
    });
    connect(proc, &QProcess::errorOccurred, this, [this, settle](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            settle(trText("Unknown"));
    });
    QTimer::singleShot(5000, this, [this, guard, settle]() {
        if (guard && guard->state() != QProcess::NotRunning)
            guard->kill();
        else if (guard)
            settle(trText("Unknown"));
    });
    proc->start(bin, args);
}

bool AppController::tunMode() const { return m_tun->mode(); }
bool AppController::tunRunning() const { return m_proc && m_proc->tunRunning(); }
QString AppController::tunEngine() const { return m_tun->engine(); }
bool AppController::usePsiphon() const { return m_psiphonMgr && m_psiphonMgr->usePsiphon(); }
bool AppController::psiphonConnecting() const { return m_psiphonMgr && m_psiphonMgr->connecting(); }
int AppController::activePsiphonRegion() const { return m_psiphonMgr ? m_psiphonMgr->activeRegion() : -1; }
QString AppController::activeRegionCode() const
{
    return m_psiphonMgr ? m_psiphonMgr->activeRegionCode() : QString();
}
int AppController::currentRegionRow() const { return m_psiphonMgr ? m_psiphonMgr->regionRow() : -1; }
QString AppController::logText() const { return m_log ? m_log->text() : QString(); }
qint64 AppController::downloadTotalBytes() const
{
    return m_traffic ? static_cast<qint64>(m_traffic->downloadTotal()) : 0;
}
qint64 AppController::uploadTotalBytes() const
{
    return m_traffic ? static_cast<qint64>(m_traffic->uploadTotal()) : 0;
}
double AppController::downloadRate() const { return m_traffic ? m_traffic->downloadRate() : 0.0; }
double AppController::uploadRate() const { return m_traffic ? m_traffic->uploadRate() : 0.0; }

// Byte/duration formatting for the UI (moved out of QML JS): same
// thresholds and rounding as the former in-QML helpers.
QString AppController::formatBytes(qint64 bytes) const
{
    if (bytes < 1024)
        return QStringLiteral("%1 B").arg(qMax<qint64>(bytes, 0));
    static const char *units[] = {"KB", "MB", "GB", "TB"};
    double v = static_cast<double>(bytes) / 1024.0;
    int i = 0;
    while (v >= 1024.0 && i < 3) {
        v /= 1024.0;
        ++i;
    }
    return QStringLiteral("%1 %2").arg(v, 0, 'f', 1).arg(QString::fromLatin1(units[i]));
}

QString AppController::formatDuration(qint64 seconds) const
{
    const qint64 s = qMax<qint64>(seconds, 0);
    return QStringLiteral("%1:%2:%3")
        .arg(s / 3600, 2, 10, QLatin1Char('0'))
        .arg((s % 3600) / 60, 2, 10, QLatin1Char('0'))
        .arg(s % 60, 2, 10, QLatin1Char('0'));
}
int AppController::selectedFlatIndex() const { return m_library->selectedFlat(); }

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
    m_log = new LogBuffer(this);
    m_log->setFilePath(supportDir() + QStringLiteral("/app.log"));
    connect(m_log, &LogBuffer::changed, this, &AppController::logChanged);
    m_windowState = new WindowStateManager(&m_settings, this);

    m_library = new LibraryManager(this);
    connect(m_library, &LibraryManager::changed, this, [this]() { updateStatus(); });
    const AppSettingsData saved = m_settings.load();
    m_lang = languageFromString(saved.language);
    m_tun = new TunManager(m_proc, supportDir(), this);
    if (m_proc->tunBackend()) {
        m_proc->tunBackend()->setSupportDir(supportDir());
        m_tun->setTunBackend(m_proc->tunBackend()); // one shared per-platform backend
    }
    m_tun->setMode(false);
    m_tun->setEngine(saved.tunEngine);
    connect(m_tun, &TunManager::logLine, this, &AppController::appendLog);
    connect(m_tun, &TunManager::errorOccurred, this, &AppController::errorOccurred);
    connect(m_tun, &TunManager::stateChanged, this, [this]() { updateStatus(); });
    m_themeMode = (saved.themeMode == QStringLiteral("light") || saved.themeMode == QStringLiteral("dark"))
                      ? saved.themeMode
                      : QStringLiteral("system");
    m_lastSubscriptionUrl = saved.subscriptionUrl;

    m_psiphonMgr = new PsiphonManager(m_proc, supportDir(), this);
    m_psiphonMgr->setProxyAppliedProvider([this]() { return m_proxyApplied; });
    m_psiphonMgr->setAppliedProxyPortProvider([this]() { return m_appliedProxyPort; });
    m_psiphonMgr->setTunSelectorFn([this](bool restart) { applyTunSelector(restart); });
    connect(m_psiphonMgr, &PsiphonManager::logLine, this, &AppController::appendLog);
    connect(m_psiphonMgr, &PsiphonManager::stateChanged, this, [this]() { updateStatus(); });
    connect(m_psiphonMgr, &PsiphonManager::proxyRefreshRequested, this, [this]() {
        if (m_proxyApplied)
            applyProxy(true);
    });
    connect(m_psiphonMgr, &PsiphonManager::regionPersistRequested, this,
            [this](int index) { m_settings.setRegion(index, RegionCatalog::codeAt(index)); });

    m_traffic = new TrafficMonitor(m_proc, this);
    connect(m_traffic, &TrafficMonitor::trafficChanged, this, &AppController::trafficChanged);

    m_engineCfg = new EngineConfigService(m_library, m_proc, m_tun, supportDir(), this);
    m_engineCfg->setTrafficMonitor(m_traffic);
    connect(m_engineCfg, &EngineConfigService::logLine, this, &AppController::appendLog);
    connect(m_engineCfg, &EngineConfigService::errorOccurred, this, &AppController::errorOccurred);
    connect(m_engineCfg, &EngineConfigService::engineNameResolved, this,
            [this](const QString &name) { m_engineName = name; });

    applyLanguage();

    connect(m_subMgr, &SubscriptionManager::linksReady, this, &AppController::onLinksReady);
    connect(m_subMgr, &SubscriptionManager::fetchFailed, this, &AppController::onFetchFailed);
    connect(m_proc, &ProcessManager::output, this, &AppController::appendLog);
    connect(m_proc, &ProcessManager::stateChanged, this, [this]() { updateStatus(); });
    connect(m_proc, &ProcessManager::connectedRegion, m_psiphonMgr, &PsiphonManager::onConnectedRegion);
    connect(m_proc, &ProcessManager::engineStartupFailed, this, [this](const QString &details) {
        emit errorOccurred(trText("Engine failed to start:\n%1").arg(details));
    });

    m_pinger = new PingManager(this);
    m_pinger->setEngineProvider([this](int row, int port, QString &bin, QStringList &args) {
        return m_engineCfg->buildPingEngineConfig(row, port, bin, args);
    });
    connect(m_pinger, &PingManager::rowStarted, this, &AppController::onPingRowStarted);
    connect(m_pinger, &PingManager::engineStarted, this, [this](int row) {
        appendLog(trText("Testing config %1 ...").arg(row + 1));
    });
    connect(m_pinger, &PingManager::rowFinished, this, &AppController::onPingRowFinished);
    connect(m_pinger, &PingManager::logLine, this, &AppController::appendLog);
    connect(m_pinger, &PingManager::allFinished, this, [this]() { appendLog(trText("Ping all finished.")); });

    m_tray = new TrayManager(this);
    connect(m_tray, &TrayManager::connectToggleRequested, this, [this]() { toggleConnection(); });
    connect(m_tray, &TrayManager::psiphonToggleRequested, this, [this](bool on) { setUsePsiphon(on); });
    connect(m_tray, &TrayManager::showRequested, this, [this]() { showQmlWindow(); });
    connect(m_tray, &TrayManager::quitRequested, this, [this]() { quitApp(); });
    connect(m_tray, &TrayManager::activated, this, &AppController::trayActivated);
    refreshTray();
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() { shutdownCleanly(); });
    DockReopen::install(this); // Dock-icon click while hidden reopens the window (macOS)

    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this]() { updateStatus(); });
    timer->start(1000);

    // Apply persisted library + selections (programmatic changes must not restart processes)
    m_suppressConfigRestart = true;
    m_library->load(saved);
    const int codeIdx = saved.regionCode.isEmpty() ? -1 : RegionCatalog::indexOfCode(saved.regionCode);
    const int wantRow = codeIdx >= 0 ? codeIdx : saved.regionIndex;
    if (wantRow >= 0 && wantRow < RegionCatalog::count())
        m_psiphonMgr->setRegionRow(wantRow);
    else
        m_psiphonMgr->setRegionRow(0); // no country selected yet: default to the first one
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

    m_psiphonMgr->onRegionChanged(currentRegionRow());
    if (!m_library->links().isEmpty())
        appendLog(trText("Saved configs loaded."));
    updateStatus();
    // Fill the About page's bundled-tool versions in the background
    // (async processes; no UI blocking).
    refreshToolVersions();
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
    return m_windowState->restore(window);
}

void AppController::shutdownCleanly()
{
    m_windowState->save();
    m_wantConnected = false;
    m_quitting = true;
    m_proc->stopAll();
    m_tun->cleanupAfterStop();
    if (m_proxyApplied) {
        QString err;
        if (SystemProxy::remove(err))
            m_proxyApplied = false;
    }
    // Delete the root-owned TUN helper copy last (TUN pre-core already
    // stopped above): no standing NOPASSWD copy persists between runs.
    // The next TUN start recreates it with one elevated prompt.
    m_proc->removeInstalledHelper();
}

void AppController::refreshTray()
{
    if (!m_tray)
        return;
    const bool engine = isXrayRunning();
    const bool psiphon = isPsiphonRunning();
    QString state;
    if (psiphon && activePsiphonRegion() >= 0)
        state = trText("Connected via Psiphon (%1)").arg(RegionCatalog::codeAt(activePsiphonRegion()));
    else if (psiphon)
        state = trText("Connected via Psiphon");
    else if (engine)
        state = trText("Connected");
    else
        state = trText("Disconnected");
    m_tray->refresh(engine || psiphon, psiphon,
                    QStringLiteral("PsiphonOverXray — ") + state,
                    (engine || psiphon) ? trText("Disconnect") : trText("Connect"),
                    usePsiphon(), engine,
                    trText("Use Psiphon tunnel"), trText("Show window"), trText("Quit completely"));
}

QString AppController::supportDir() const
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(dir);
    return dir;
}

int AppController::currentProxyPort() const
{
    return m_proc->psiphonRunning() ? RegionCatalog::kPsiphonSocksPort : RegionCatalog::kXraySocksPort;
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
        if (!settings.value(QStringLiteral("address")).toString().isEmpty()) {
            // Flat Xray settings (current format).
            addr = settings.value(QStringLiteral("address")).toString();
            port = settings.value(QStringLiteral("port")).toVariant().toInt();
        } else if (!vnext.isEmpty()) {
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
    d.tunEngine = m_tun->engine();
    d.themeMode = m_themeMode;
    d.language = languageToString(m_lang);
    m_settings.save(d);
    m_library->persist();
}

void AppController::applyLanguage()
{
    // Persian UI uses the bundled IRANSans family; English keeps the
    // platform default font captured before the first switch.
    static const QFont defaultFont = qApp->font();
    static bool iransansRegistered = false;
    static QString iransansFamily;
    if (!iransansRegistered) {
        iransansRegistered = true;
        const QStringList fontFiles{
            QStringLiteral(":/fonts/IRANSans-Regular.ttf"),
            QStringLiteral(":/fonts/IRANSans-Medium.ttf"),
            QStringLiteral(":/fonts/IRANSans-Bold.ttf"),
        };
        for (const QString &fontFile : fontFiles) {
            const int fontId = QFontDatabase::addApplicationFont(fontFile);
            if (fontId >= 0 && iransansFamily.isEmpty())
                iransansFamily = QFontDatabase::applicationFontFamilies(fontId).value(0);
        }
    }
    if (m_lang == AppLanguage::Fa && !iransansFamily.isEmpty()) {
        QFont faFont = defaultFont;
        faFont.setFamily(iransansFamily);
        qApp->setFont(faFont);
    } else {
        qApp->setFont(defaultFont);
    }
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
    refreshTray(); // tray texts are set from AppController; re-apply in the new language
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

void AppController::updateStatus()
{
    const bool runningNow = isRunning();
    if (runningNow && m_traffic && !m_traffic->active())
        beginSession();
    else if (!runningNow && m_traffic && m_traffic->active())
        endSession();
    m_psiphonMgr->syncProcessState();
    // Watchdog: if the user asked for a live session but a part (engine,
    // Psiphon tunnel, TUN pre-core) died minutes later, restart it instead
    // of leaving traffic blackholed or leaking outside the tunnel while
    // the UI still claims "connected". Requires the gap to persist across
    // two polls so intentional restarts (region/config switch) don't race.
    if (m_wantConnected && !m_tunTransition && !m_watchdogCooling) {
        const bool eng = m_proc->xrayRunning();
        const bool psi = m_proc->psiphonRunning();
        const bool tun = m_proc->tunRunning();
        const bool missing = !eng || (m_psiphonMgr->wantPsiphon() && !psi) || (m_tun->mode() && eng && !tun);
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
    const QString key = QStringList{
                            QString::number(xrayRunning ? 1 : 0), QString::number(psiphonRunning ? 1 : 0),
                            QString::number(m_proxyApplied ? 1 : 0), QString::number(m_appliedProxyPort),
                            QString::number(activePsiphonRegion()), QString::number(currentRegionRow()),
                            QString::number(selectedFlatIndex()), m_engineName,
                            languageToString(m_lang), QString::number(usePsiphon() ? 1 : 0),
                            QString::number(m_useSystemProxy ? 1 : 0),
                            QString::number(m_tun->mode() ? 1 : 0),
                            QString::number(m_proc->tunRunning() ? 1 : 0),
                            QString::number(psiphonConnecting() ? 1 : 0), m_tun->engine()}
                            .join(QLatin1Char('|'));
    if (key != m_lastUiStateKey) {
        m_lastUiStateKey = key;
        refreshTray(); // the key covers running/psiphon/language changes
        emit uiStateChanged();
    }
}

void AppController::beginSession()
{
    if (m_traffic)
        m_traffic->beginSession();
}

void AppController::endSession()
{
    if (m_traffic)
        m_traffic->endSession();
}

void AppController::restartDroppedParts()
{
    appendLog(trText("Watchdog: restarting dropped connection parts..."));
    if (!m_proc->xrayRunning()) {
        QString binName;
        QStringList args;
        // validate=false: the initial failure already dialogued; do not
        // re-pop it on every watchdog retry.
        if (m_engineCfg->writeCoreConfig(binName, args, false)) {
            const QString bin = m_proc->findBinary(binName);
            if (!bin.isEmpty())
                m_proc->startEngine(bin, args);
        }
    }
    if (m_proc->xrayRunning() && m_psiphonMgr->wantPsiphon() && !m_proc->psiphonRunning())
        m_psiphonMgr->startForRegion(currentRegionRow());
    if (m_tun->mode() && m_proc->xrayRunning() && !m_proc->tunRunning())
        m_tun->startPreCore(usePsiphon() && m_proc->psiphonRunning());
    updateStatus();
}

void AppController::appendLog(const QString &text)
{
    m_log->append(text);
}

void AppController::clearLog()
{
    m_log->clear();
}

QString AppController::clipboardText() const
{
    const QClipboard *clip = QGuiApplication::clipboard();
    return clip ? clip->text() : QString();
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

void AppController::setConfigPingText(int row, const QString &text)
{
    if (row >= 0 && row < m_library->links().size())
        m_pingPayloadByRow.insert(row, m_library->links().at(row));
    m_library->setPingSuffix(row, text);
    // The QML model is configRows (NOTIFY uiStateChanged): without this the
    // per-row ping text is computed but never shown in the QML ping column.
    emit uiStateChanged();
}

void AppController::onPingRowStarted(int row)
{
    setConfigPingText(row, trText("Pinging…"));
}

void AppController::onPingRowFinished(int row, bool ok, bool timedOut, qint64 ms)
{
    const QString result = ok ? trText("%1 ms").arg(ms)
                              : (timedOut ? trText("Timeout") : trText("Failed"));
    const QString payload = m_pingPayloadByRow.take(row);
    if (!payload.isEmpty()) {
        m_library->setPingSuffixForPayload(payload, result);
        emit uiStateChanged();
    } else {
        setConfigPingText(row, result);
    }
    appendLog(trText("Ping %1: %2").arg(row + 1).arg(result));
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
    if (!m_engineCfg->writeCoreConfig(binName, args)) {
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
    if (m_proc->psiphonRunning())
        m_psiphonMgr->startForRegion(currentRegionRow());
    updateStatus();
}

void AppController::applyTunSelector(bool restartTun2Proxy)
{
    const bool psiphonActive = usePsiphon() && m_proc->psiphonRunning();
    if (m_tun->engine() == QStringLiteral("tun2proxy") || m_tun->engine() == QStringLiteral("xray")) {
        // No runtime selector in tun2proxy/Xray TUN: restart the pre-core
        // aimed at the current upstream (engine SOCKS vs Psiphon SOCKS).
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
    QString normalized = (engine == QStringLiteral("singbox") || engine == QStringLiteral("xray"))
                               ? engine
                               : QStringLiteral("tun2proxy");
#if defined(Q_OS_WIN)
    // Keep the persisted choice usable on Windows (no tun2proxy TUN there).
    if (normalized == QStringLiteral("tun2proxy"))
        normalized = QStringLiteral("singbox");
#endif
    if (m_tun->engine() == normalized || m_tunTransition)
        return;
    const QString old = m_tun->engine();
    m_tun->setEngine(normalized);
    m_settings.setTunEngine(normalized);
    appendLog(trText("Tunnel engine: %1").arg(normalized));
    if (m_proc->tunRunning()) {
        m_tunTransition = true;
        // The engine config depends on the TUN engine (forced real DNS in
        // tun2proxy mode, see EngineConfigService): rewrite + restart the
        // engine (and Psiphon behind it) for the new engine, otherwise a
        // mid-session switch to tun2proxy leaves the engine resolving its
        // server through tun2proxy's fake-IP DNS and traffic dies.
        auto rewriteEngineConfig = [this]() {
            if (!m_proc->xrayRunning())
                return;
            QString binName;
            QStringList args;
            if (!m_engineCfg->writeCoreConfig(binName, args))
                return;
            const QString bin = m_proc->findBinary(binName);
            if (bin.isEmpty())
                return;
            m_proc->restartEngine(bin, args);
            if (m_proc->psiphonRunning())
                m_psiphonMgr->startForRegion(currentRegionRow());
        };
        rewriteEngineConfig();
        m_tun->stopPreCore();
        if (!m_tun->startPreCore(usePsiphon() && m_proc->psiphonRunning())) {
            m_tun->setEngine(old);
            m_settings.setTunEngine(old);
            rewriteEngineConfig();
            m_tun->startPreCore(usePsiphon() && m_proc->psiphonRunning());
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
            if (m_engineCfg->writeCoreConfig(binName, args)) {
                const QString bin = m_proc->findBinary(binName);
                if (bin.isEmpty()) {
                    emit errorOccurred(trText("Engine binary (%1) not found.").arg(binName));
                } else {
                    m_proc->restartEngine(bin, args);
                    restarted = m_proc->xrayRunning();
                    if (restarted && m_proc->psiphonRunning())
                        m_psiphonMgr->startForRegion(currentRegionRow());
                }
            }
            if (!restarted || !m_tun->startPreCore(usePsiphon() && m_proc->psiphonRunning())) {
                // Roll back: never leave the user on a direct connection
                // with the system proxy removed and no tunnel.
                m_tun->setMode(false);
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
    if (!m_engineCfg->writeCoreConfig(coreBinName, coreArgs))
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

    if (m_tun->mode() && !m_tun->startPreCore(usePsiphon() && m_proc->psiphonRunning())) {
        appendLog(trText("Connection aborted without TUN; engine stopped."));
        m_proc->stopAll();
        updateStatus();
        return;
    }

    // Reconnect Psiphon to the previously selected region when it was on
    // before Disconnect (the switch itself is session-only).
    if (usePsiphon() && currentRegionRow() >= 0)
        m_psiphonMgr->startForRegion(currentRegionRow());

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
    if (psiphonConnecting())
        return; // tunnel handshake in progress: ignore toggle spam until it settles
    m_tunTransition = true;
    if (m_proc->xrayRunning() || m_proc->psiphonRunning()) {
        m_wantConnected = false;
        appendLog(trText("Disconnecting..."));
        // Disconnecting also turns the TUN switch off (in memory only;
        // session switches are never persisted), so the next Connect
        // starts in system-proxy mode instead of silently re-enabling
        // the tunnel.
        if (m_tun->mode()) {
            m_tun->setMode(false);
        }
        m_psiphonMgr->setConnecting(false);
        m_proc->stopAll();
        QFile::remove(supportDir() + QStringLiteral("/tun.pid"));
        m_tun->cleanupAfterStop();
        m_psiphonMgr->resetSessionState();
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
    auto pingColorForSuffix = [this](const QString &suffix) {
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
        return col;
    };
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
                const QString suffix = m_library->pingSuffixForFlat(flat);
                m.insert(QStringLiteral("name"), displayNameForEntry(link));
                m.insert(QStringLiteral("isGroup"), false);
                m.insert(QStringLiteral("collapsed"), false);
                m.insert(QStringLiteral("flatIndex"), flat);
                m.insert(QStringLiteral("entryIndex"), e);
                m.insert(QStringLiteral("pingText"), suffix);
                m.insert(QStringLiteral("pingTimeout"), suffix.contains(trText("Timeout")));
                m.insert(QStringLiteral("pingColor"), pingColorForSuffix(suffix));
                m.insert(QStringLiteral("selected"), flat == selectedFlatIndex());
                if (!collapsed)
                    rows.append(m);
                ++flat;
            }
        } else {
            QVariantMap m;
            const QString suffix = m_library->pingSuffixForFlat(flat);
            m.insert(QStringLiteral("name"), displayNameForEntry(entry.payload));
            m.insert(QStringLiteral("isGroup"), false);
            m.insert(QStringLiteral("collapsed"), false);
            m.insert(QStringLiteral("flatIndex"), flat);
            m.insert(QStringLiteral("entryIndex"), e);
            m.insert(QStringLiteral("pingText"), suffix);
            m.insert(QStringLiteral("pingTimeout"), suffix.contains(trText("Timeout")));
            m.insert(QStringLiteral("pingColor"), pingColorForSuffix(suffix));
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
        m.insert(QStringLiteral("pingText"), m_psiphonMgr->pingText(i));
        m.insert(QStringLiteral("pingColor"), m_psiphonMgr->pingColor(i));
        m.insert(QStringLiteral("pingTimeout"), m_psiphonMgr->pingText(i).contains(trText("Timeout")));
        m.insert(QStringLiteral("active"), i == activePsiphonRegion());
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

bool AppController::addConfigsFromText(const QString &textIn)
{
    const QString text = textIn.trimmed();
    if (text.isEmpty()) {
        emit errorOccurred(trText("Paste config links or a config JSON here."));
        return false;
    }

    // Every config in the text, in order (see LinkConverter): share URIs
    // and JSON objects, duplicates collapsed, surrounding prose ignored.
    QString firstError;
    const QStringList payloads = LinkConverter::extractConfigPayloads(text, firstError);

    if (payloads.isEmpty()) {
        emit errorOccurred(!firstError.isEmpty() ? firstError
                                                  : trText("No config found in the text."));
        return false;
    }

    const int newFlat = m_library->links().size();
    for (const QString &payload : payloads) {
        LibraryManager::Entry e;
        e.isSubscription = false;
        e.payload = payload;
        m_library->appendEntry(e);
    }
    m_suppressConfigRestart = true;
    m_library->rebuild(newFlat);
    m_suppressConfigRestart = false;
    m_library->setSelectedFlat(newFlat);
    onConfigChanged();
    saveAllSettings();
    appendLog(payloads.size() == 1 ? trText("Config added.")
                                    : trText("Added %1 configs.").arg(payloads.size()));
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

void AppController::pingSubscriptionEntry(int entryIndex)
{
    if (entryIndex < 0 || entryIndex >= m_library->entries().size())
        return;
    const int start = m_library->flatStartForEntry(entryIndex);
    const int count = m_library->entries().at(entryIndex).links.size();
    if (count <= 0 || start < 0)
        return;
    m_pinger->pingRange(start, count);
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
    m_psiphonMgr->setUsePsiphon(on);
}

void AppController::selectRegion(int index)
{
    m_psiphonMgr->selectRegion(index);
}

void AppController::pingRegion(int index)
{
    m_psiphonMgr->pingRegionRow(index);
}

void AppController::setLanguageByCode(const QString &code)
{
    setLanguage(code == QStringLiteral("en") ? AppLanguage::En : AppLanguage::Fa);
}

void AppController::quitCompletely()
{
    quitApp();
}
