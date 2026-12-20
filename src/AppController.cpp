#include "AppController.h"

#include <QAction>
#include <QActionGroup>
#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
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

#include "Version.h"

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
const QRegularExpression kDefaultIfaceRe(QStringLiteral("interface:\\s*(\\S+)"));
QColor pingColorForMs(qint64 ms)
{
    return ms < 300 ? QColor(22, 163, 74) : (ms < 1000 ? QColor(217, 119, 6) : QColor(220, 38, 38));
}
} // namespace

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
    const AppSettingsData saved = m_settings.load();
    m_lang = languageFromString(saved.language);
    m_usePsiphon = saved.usePsiphon;
    m_tunMode = saved.tunMode;
    m_tunEngine = (saved.tunEngine == QStringLiteral("tun2proxy")) ? saved.tunEngine : QStringLiteral("singbox");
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

    m_tray = new QSystemTrayIcon(makeTrayIcon(), this);
    m_tray->setToolTip(QStringLiteral("PsiphonOverXray v") + QStringLiteral(APP_VERSION));
    auto *trayMenu = new QMenu(); // no widget parent (controller is a QObject); tray takes ownership
    m_showAction = trayMenu->addAction(trText("Show window"), this, [this]() { showQmlWindow(); });
    trayMenu->addSeparator();
    m_quitAction = trayMenu->addAction(trText("Quit completely"), this, [this]() { quitApp(); });
    m_tray->setContextMenu(trayMenu);
    connect(m_tray, &QSystemTrayIcon::activated, this, &AppController::trayActivated);
    m_tray->show();
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() { shutdownCleanly(); });

    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this]() { updateStatus(); });
    timer->start(1000);

    // Apply persisted library + selections (programmatic changes must not restart processes)
    m_suppressConfigRestart = true;
    loadLibrary(saved);
    const int codeIdx = saved.regionCode.isEmpty() ? -1 : RegionCatalog::indexOfCode(saved.regionCode);
    const int wantRow = codeIdx >= 0 ? codeIdx : saved.regionIndex;
    if (wantRow >= 0 && wantRow < RegionCatalog::count())
        m_regionRow = wantRow;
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
    if (QFile::exists(tunDnsBackupPath()) && !m_proc->tunRunning())
        restoreTunDnsServers(false);
    // Drop stale pidfiles from dead sessions so they don't look alive.
    if (!m_proc->tunRunning()) {
        QFile::remove(supportDir() + QStringLiteral("/tun.pid"));
        QFile::remove(supportDir() + QStringLiteral("/tun-core.pid"));
        removeTunInterfaceDns();
    }

    onRegionChanged(currentRegionRow());
    if (!m_links.isEmpty())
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

void AppController::shutdownCleanly()
{
    m_quitting = true;
    m_proc->stopAll();
    removeTunInterfaceDns();
    restoreTunDnsServers(true);
    if (m_proxyApplied) {
        QString err;
        if (SystemProxy::remove(err))
            m_proxyApplied = false;
    }
}

QIcon AppController::makeTrayIcon() const
{
    QPixmap pix(64, 64);
    pix.fill(Qt::transparent);
    QPainter painter(&pix);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(QColor(17, 24, 39));
    painter.setPen(Qt::NoPen);
    painter.drawRoundedRect(2, 2, 60, 60, 12, 12);
    painter.setPen(Qt::white);
    QFont font = painter.font();
    font.setPointSize(28);
    font.setBold(true);
    painter.setFont(font);
    painter.drawText(pix.rect(), Qt::AlignCenter, QStringLiteral("P"));
    return QIcon(pix);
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
    return m_selectedFlat;
}

QString AppController::displayNameForLink(const QString &link)
{
    const QUrl u(link);
    const QString remark = LinkConverter::percentDecode(u.fragment());
    if (!remark.isEmpty())
        return remark;
    return QStringLiteral("%1://%2:%3").arg(u.scheme(), u.host(), QString::number(u.port()));
}

QString AppController::displayNameForEntry(const QString &payload) const
{
    const QString t = payload.trimmed();
    if (!t.startsWith(QLatin1Char('{')))
        return displayNameForLink(t);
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

void AppController::rebuildTree(int restoreFlatIndex)
{
    m_links.clear();
    for (const LibraryEntry &e : std::as_const(m_entries)) {
        if (e.isSubscription) {
            for (const QString &link : e.links)
                m_links.append(link);
        } else {
            m_links.append(e.payload);
        }
    }
    m_configPingSuffixes.assign(m_links.size(), QString());
    m_selectedFlat = (restoreFlatIndex >= 0 && restoreFlatIndex < m_links.size()) ? restoreFlatIndex : -1;
}

void AppController::persistLibrary()
{
    QJsonArray arr;
    for (const LibraryEntry &e : std::as_const(m_entries)) {
        QJsonObject o;
        if (e.isSubscription) {
            o.insert(QStringLiteral("type"), QStringLiteral("subscription"));
            o.insert(QStringLiteral("url"), e.url);
            QJsonArray links;
            for (const QString &l : e.links)
                links.append(l);
            o.insert(QStringLiteral("links"), links);
        } else {
            o.insert(QStringLiteral("type"), QStringLiteral("single"));
            o.insert(QStringLiteral("payload"), e.payload);
        }
        arr.append(o);
    }
    QSettings settings;
    settings.setValue(QStringLiteral("libraryEntries"),
                      QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)));
    settings.setValue(QStringLiteral("configLinks"), m_links);
    settings.sync();
}

void AppController::loadLibrary(const AppSettingsData &saved)
{
    m_entries.clear();
    QSettings settings;
    const QString json = settings.value(QStringLiteral("libraryEntries")).toString();
    bool loaded = false;
    if (!json.isEmpty()) {
        const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
        if (doc.isArray()) {
            const QJsonArray arr = doc.array();
            for (const QJsonValue &v : std::as_const(arr)) {
                const QJsonObject o = v.toObject();
                LibraryEntry e;
                if (o.value(QStringLiteral("type")).toString() == QStringLiteral("subscription")) {
                    e.isSubscription = true;
                    e.url = o.value(QStringLiteral("url")).toString();
                    const QJsonArray links = o.value(QStringLiteral("links")).toArray();
                    for (const QJsonValue &lv : std::as_const(links))
                        e.links.append(lv.toString());
                    m_entries.append(e);
                    loaded = true;
                } else if (o.value(QStringLiteral("type")).toString() == QStringLiteral("single")) {
                    e.isSubscription = false;
                    e.payload = o.value(QStringLiteral("payload")).toString();
                    if (!e.payload.isEmpty()) {
                        m_entries.append(e);
                        loaded = true;
                    }
                }
            }
        }
    }
    if (!loaded) {
        for (const QString &link : saved.configLinks) {
            LibraryEntry e;
            e.isSubscription = false;
            e.payload = link;
            m_entries.append(e);
        }
    }
    rebuildTree(saved.selectedConfigIndex);
}

void AppController::saveAllSettings()
{
    AppSettingsData d;
    d.subscriptionUrl = m_lastSubscriptionUrl;
    d.configLinks = m_links;
    d.selectedConfigIndex = selectedFlatIndex();
    d.regionIndex = currentRegionRow();
    d.regionCode = RegionCatalog::codeAt(currentRegionRow());
    d.modeIndex = 0;
    d.tunMode = m_tunMode;
    d.tunEngine = m_tunEngine;
    d.themeMode = m_themeMode;
    d.language = languageToString(m_lang);
    m_settings.save(d);
    persistLibrary();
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
        applyTunSelector(true); // TUN traffic now exits via Psiphon
        QTimer::singleShot(20000, this, [this, index]() {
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
    appendLog(trText("Testing region %1 ...").arg(RegionCatalog::codeAt(row)));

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
        appendLog(trText("Ping region %1: %2")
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
    m_settings.setUsePsiphon(on);
    if (on) {
        appendLog(trText("Psiphon on — pick a region."));
        if (m_proc->xrayRunning())
            startPsiphonForRegion(currentRegionRow());
    } else {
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
                            QString::number(m_tunMode ? 1 : 0), m_tunEngine}
                            .join(QLatin1Char('|'));
    if (key != m_lastUiStateKey) {
        m_lastUiStateKey = key;
        emit uiStateChanged();
    }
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

bool AppController::entryHostPort(const QString &payload, QString &host, int &port) const
{
    const QString t = payload.trimmed();
    if (!t.startsWith(QLatin1Char('{'))) {
        if (t.startsWith(QStringLiteral("vmess://"))) {
            const QByteArray dec = QByteArray::fromBase64(t.mid(8).toUtf8());
            const QJsonDocument doc = QJsonDocument::fromJson(dec);
            if (!doc.isObject())
                return false;
            const QJsonObject v = doc.object();
            host = v.value(QStringLiteral("add")).toString();
            port = v.value(QStringLiteral("port")).toVariant().toInt();
            return !host.isEmpty() && port > 0;
        }
        const QUrl u(t);
        host = u.host();
        port = u.port(443);
        return !host.isEmpty() && port > 0;
    }
    QJsonObject out;
    CoreEngine engine = CoreEngine::Xray;
    QString err;
    if (!LinkConverter::outboundFromJsonText(t, engine, out, err))
        return false;
    if (engine == CoreEngine::SingBox) {
        host = out.value(QStringLiteral("server")).toString();
        port = out.value(QStringLiteral("server_port")).toVariant().toInt();
    } else {
        const QJsonObject settings = out.value(QStringLiteral("settings")).toObject();
        const QJsonArray vnext = settings.value(QStringLiteral("vnext")).toArray();
        const QJsonArray servers = settings.value(QStringLiteral("servers")).toArray();
        if (!vnext.isEmpty()) {
            host = vnext.first().toObject().value(QStringLiteral("address")).toString();
            port = vnext.first().toObject().value(QStringLiteral("port")).toVariant().toInt();
        } else if (!servers.isEmpty()) {
            host = servers.first().toObject().value(QStringLiteral("address")).toString();
            port = servers.first().toObject().value(QStringLiteral("port")).toVariant().toInt();
        }
    }
    return !host.isEmpty() && port > 0;
}

void AppController::pingSelected()
{
    const int row = selectedFlatIndex();
    if (row < 0 || row >= m_links.size()) {
        appendLog(trText("Select a config from the list first."));
        return;
    }
    m_pinger->pingRow(row);
}

void AppController::pingAll()
{
    if (m_links.isEmpty()) {
        appendLog(trText("The config list is empty."));
        return;
    }
    m_pinger->pingAll(m_links.size());
}

void AppController::setConfigPingText(int row, const QString &text, const QColor &color)
{
    if (row < 0 || row >= m_links.size())
        return;
    if (row >= m_configPingSuffixes.size())
        m_configPingSuffixes.resize(m_links.size());
    m_configPingSuffixes[row] = text;
    Q_UNUSED(color); // widget column is gone; color is derived for QML in configRows()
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
    if (row < 0 || row >= m_links.size())
        return false;
    const QString payload = m_links.at(row);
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
    if (m_tunMode)
        injectTunBind(outbound, engine);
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
    if (flat < 0 || flat >= m_links.size())
        return;
    const int prevFlat = selectedFlatIndex();
    int counter = 0;
    for (int e = 0; e < m_entries.size(); ++e) {
        LibraryEntry &entry = m_entries[e];
        const int cnt = entry.isSubscription ? entry.links.size() : 1;
        if (flat < counter + cnt) {
            const int within = flat - counter;
            if (entry.isSubscription) {
                entry.links.removeAt(within);
                if (entry.links.isEmpty())
                    m_entries.removeAt(e);
            } else {
                m_entries.removeAt(e);
            }
            break;
        }
        counter += cnt;
    }

    int newCount = 0;
    for (const LibraryEntry &en : std::as_const(m_entries))
        newCount += en.isSubscription ? en.links.size() : 1;

    m_suppressConfigRestart = true;
    rebuildTree(-1);
    m_suppressConfigRestart = false;
    persistLibrary();

    if (newCount == 0) {
        saveAllSettings();
        m_proc->stopAll();
        appendLog(trText("Config deleted."));
        updateStatus();
        return;
    }
    const int target = qMax(0, qMin(prevFlat, newCount - 1));
    m_selectedFlat = target;
    onConfigChanged();
    saveAllSettings();
    appendLog(trText("Config deleted."));
    updateStatus();
}

void AppController::deleteSubscriptionGroup(int entryIndex)
{
    if (entryIndex < 0 || entryIndex >= m_entries.size())
        return;
    const int prevFlat = selectedFlatIndex();
    int groupStart = 0;
    for (int i = 0; i < entryIndex; ++i)
        groupStart += m_entries.at(i).isSubscription ? m_entries.at(i).links.size() : 1;
    const int groupCount = m_entries.at(entryIndex).links.size();
    m_entries.removeAt(entryIndex);

    int newCount = 0;
    for (const LibraryEntry &en : std::as_const(m_entries))
        newCount += en.isSubscription ? en.links.size() : 1;

    int targetFlat = -1;
    if (newCount > 0) {
        if (prevFlat < groupStart)
            targetFlat = prevFlat;
        else if (prevFlat < groupStart + groupCount)
            targetFlat = qMin(groupStart, newCount - 1);
        else
            targetFlat = prevFlat - groupCount;
        targetFlat = qMax(0, targetFlat);
    }

    m_suppressConfigRestart = true;
    rebuildTree(-1);
    m_suppressConfigRestart = false;
    persistLibrary();

    if (newCount == 0) {
        saveAllSettings();
        m_proc->stopAll();
        appendLog(trText("Subscription deleted."));
        updateStatus();
        return;
    }
    m_selectedFlat = targetFlat;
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
    const QString prevPayload = (prevFlat >= 0 && prevFlat < m_links.size()) ? m_links.at(prevFlat) : QString();
    const bool isUpdate = m_pendingUpdateEntry >= 0 && m_pendingUpdateEntry < m_entries.size();
    if (isUpdate) {
        m_entries[m_pendingUpdateEntry].links = links;
    } else {
        LibraryEntry e;
        e.isSubscription = true;
        e.url = m_pendingSubUrl;
        e.links = links;
        m_entries.append(e);
    }
    m_pendingUpdateEntry = -1;
    m_pendingSubUrl.clear();

    m_suppressConfigRestart = true;
    rebuildTree(-1);
    int target = prevPayload.isEmpty() ? -1 : m_links.indexOf(prevPayload);
    const bool contentChanged = !prevPayload.isEmpty() && target < 0;
    if (target < 0 && !m_links.isEmpty())
        target = qMin(qMax(prevFlat, 0), m_links.size() - 1);
    if (target >= 0 && target < m_links.size())
        m_selectedFlat = target;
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
    appendLog(trText("✅ Psiphon connected — egress region: %1")
                  .arg(code));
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

QString AppController::defaultInterfaceName() const
{
#if defined(Q_OS_MACOS)
    // Prefer the Wi-Fi device (e.g. en0): binding the engine outbound to the
    // physical interface keeps its own traffic out of the TUN utun (loop
    // protection, same anti-loop idea).
    QProcess proc;
    proc.start(QStringLiteral("/usr/sbin/networksetup"), {QStringLiteral("-listallhardwareports")});
    if (proc.waitForFinished(3000)) {
        const QStringList lines = QString::fromUtf8(proc.readAllStandardOutput()).split(QLatin1Char('\n'));
        QString currentPort;
        for (const QString &line : lines) {
            const QString t = line.trimmed();
            if (t.startsWith(QStringLiteral("Hardware Port:")))
                currentPort = t.mid(QStringLiteral("Hardware Port:").size()).trimmed();
            else if (currentPort == QStringLiteral("Wi-Fi") && t.startsWith(QStringLiteral("Device:"))) {
                const QString dev = t.mid(QStringLiteral("Device:").size()).trimmed();
                if (!dev.isEmpty())
                    return dev;
            }
        }
    }
    QProcess route;
    route.start(QStringLiteral("/sbin/route"), {QStringLiteral("-n"), QStringLiteral("get"), QStringLiteral("default")});
    if (route.waitForFinished(3000)) {
        const auto &re = kDefaultIfaceRe;
        const auto m = re.match(QString::fromUtf8(route.readAllStandardOutput()));
        if (m.hasMatch())
            return m.captured(1);
    }
#endif
    return QString();
}

void AppController::injectTunBind(QJsonObject &outbound, CoreEngine engine) const
{
    const QString iface = defaultInterfaceName();
    if (iface.isEmpty())
        return;
    if (engine == CoreEngine::SingBox) {
        outbound.insert(QStringLiteral("bind_interface"), iface);
    } else {
        QJsonObject ss = outbound.value(QStringLiteral("streamSettings")).toObject();
        QJsonObject sockopt = ss.value(QStringLiteral("sockopt")).toObject();
        sockopt.insert(QStringLiteral("interface"), iface);
        ss.insert(QStringLiteral("sockopt"), sockopt);
        outbound.insert(QStringLiteral("streamSettings"), ss);
    }
}

bool AppController::writeCoreConfig(QString &binaryName, QStringList &args)
{
    const int idx = selectedFlatIndex();
    if (idx < 0 || idx >= m_links.size()) {
        // Errors go through errorOccurred (the QML error dialog).
        emit errorOccurred(trText("Use the Add button first to add a subscription or a single config."));
        return false;
    }

    const QString payload = m_links.at(idx);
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
    if (m_tunMode)
        injectTunBind(outbound, engine);

    const bool sing = engine == CoreEngine::SingBox;
    const QString path = supportDir() + (sing ? QStringLiteral("/singbox-config.json")
                                              : QStringLiteral("/xray-config.json"));
    const QJsonObject cfg = sing ? SingBoxConfigBuilder::build(outbound, RegionCatalog::kXraySocksPort)
                                 : XrayConfigBuilder::build(outbound, RegionCatalog::kXraySocksPort);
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

QString AppController::tunDnsServiceName() const
{
    QProcess proc;
    proc.start(QStringLiteral("/usr/sbin/networksetup"), {QStringLiteral("-listallnetworkservices")});
    if (proc.waitForFinished(3000)) {
        const QStringList lines = QString::fromUtf8(proc.readAllStandardOutput()).split(QLatin1Char('\n'));
        QString first;
        for (const QString &line : lines) {
            const QString s = line.trimmed();
            if (s.isEmpty() || s.startsWith(QLatin1Char('*')))
                continue;
            if (s == QStringLiteral("Wi-Fi"))
                return s;
            if (first.isEmpty())
                first = s;
        }
        if (!first.isEmpty())
            return first;
    }
    return QStringLiteral("Wi-Fi");
}

QString AppController::tunDnsBackupPath() const
{
    return supportDir() + QStringLiteral("/tun-dns-backup.txt");
}

static bool runSudoNetworksetupDns(const QStringList &args)
{
    QProcess proc;
    QStringList full{QStringLiteral("-n"), QStringLiteral("/usr/sbin/networksetup")};
    full += args;
    proc.start(QStringLiteral("/usr/bin/sudo"), full);
    return proc.waitForStarted(3000) && proc.waitForFinished(5000) && proc.exitCode() == 0;
}

static bool runSudoScutil(const QString &script)
{
    QProcess proc;
    proc.start(QStringLiteral("/usr/bin/sudo"), {QStringLiteral("-n"), QStringLiteral("/usr/sbin/scutil")});
    if (!proc.waitForStarted(3000))
        return false;
    proc.write(script.toUtf8());
    proc.closeWriteChannel();
    return proc.waitForFinished(5000) && proc.exitCode() == 0;
}

void AppController::applyTunInterfaceDns()
{
    // Per-interface DNS on the tunnel interface itself (dynamic store):
    // the system resolver then prefers the tunnel DNS for its queries,
    // without touching the Wi-Fi service DNS at all. This is the same
    // mechanism other TUN clients use on macOS; scoped queries to the
    // LAN resolver on en0 are what used to leak.
    const QString script = QStringLiteral(
        "d.init\n"
        "d.add ServerAddresses * 172.28.0.2\n"
        "set State:/Network/Interface/utun100/DNS\n"
        "quit\n");
    if (runSudoScutil(script))
        appendLog(trText("Tunnel interface DNS set (172.28.0.2)."));
    else
        appendLog(trText("Could not set tunnel interface DNS; DNS may leak."));
}

void AppController::removeTunInterfaceDns()
{
    const QString script = QStringLiteral("remove State:/Network/Interface/utun100/DNS\nquit\n");
    runSudoScutil(script);
}

void AppController::restoreTunDnsServers(bool allowElevatedFallback)
{
    QFile bf(tunDnsBackupPath());
    if (!bf.open(QIODevice::ReadOnly))
        return;
    const QString content = QString::fromUtf8(bf.readAll());
    bf.close();
    QFile::remove(tunDnsBackupPath());
    const QString service = tunDnsServiceName();
    QStringList args{QStringLiteral("-setdnsservers"), service};
    const QStringList savedLines = content.split(QLatin1Char('\n'));
    for (const QString &line : std::as_const(savedLines)) {
        const QString s = line.trimmed();
        if (!s.isEmpty())
            args.append(s);
    }
    // No saved servers (DHCP was in use): `-setdnsservers <service>` with
    // no addresses is an ERROR on current macOS ("amount of parameters
    // was not correct") — the reset token is the literal word `empty`.
    if (args.size() == 2)
        args.append(QStringLiteral("empty"));
    if (runSudoNetworksetupDns(args)) {
        appendLog(trText("System DNS restored."));
        return;
    }
    if (!allowElevatedFallback)
        return;
    // Fallback: one elevated prompt (helper not installed).
    QStringList parts{QStringLiteral("/usr/sbin/networksetup -setdnsservers")};
    auto quoted = [](const QString &s) {
        QString c = s;
        c.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
        return QStringLiteral("'%1'").arg(c);
    };
    parts.append(quoted(service));
    for (int i = 2; i < args.size(); ++i)
        parts.append(quoted(args.at(i)));
    const QString script = QStringLiteral("do shell script \"%1\" with administrator privileges").arg(parts.join(QLatin1Char(' ')));
    QProcess proc;
    proc.start(QStringLiteral("/usr/bin/osascript"), {QStringLiteral("-e"), script});
    if (proc.waitForStarted(3000) && proc.waitForFinished(120000) && proc.exitCode() == 0)
        appendLog(trText("System DNS restored."));
    else
        appendLog(trText("Failed to restore system DNS."));
}

bool AppController::startTunPreCore()
{
    if (!m_tunMode)
        return true;
    if (m_proc->tunRunning())
        return true;
    const QString bin = m_proc->findBinary(QStringLiteral("sing-box"));
    if (bin.isEmpty()) {
        appendLog(trText("sing-box binary not found for TUN."));
        return false;
    }
    // Another tunnel/VPN owning the default route (e.g. a second utun from
    // another client) fights our auto_route routes and blackholes traffic.
    // Fail loudly (caller rolls back to system proxy) instead of silently.
    {
        QProcess route;
        route.start(QStringLiteral("/sbin/route"), {QStringLiteral("-n"), QStringLiteral("get"), QStringLiteral("default")});
        if (route.waitForFinished(3000)) {
            const auto &re = kDefaultIfaceRe;
            const auto m = re.match(QString::fromUtf8(route.readAllStandardOutput()));
            if (m.hasMatch()) {
                const QString iface = m.captured(1);
                if (iface.startsWith(QStringLiteral("utun")) && iface != QStringLiteral("utun100")) {
                    appendLog(trText("Another TUN/VPN is active (%1); turn it off first.").arg(iface));
                    emit errorOccurred(trText("Another TUN/VPN (%1) is active and conflicts with this tunnel; turn it off first.").arg(iface));
                    return false;
                }
            }
        }
    }
    if (m_tunEngine == QStringLiteral("tun2proxy")) {
        const QString bin2 = m_proc->findBinary(QStringLiteral("tun2proxy"));
        if (bin2.isEmpty()) {
            appendLog(trText("tun2proxy binary not found for TUN."));
            emit errorOccurred(trText("The tun2proxy binary is missing from the app Resources folder; place it there and rebuild."));
            return false;
        }
        appendLog(trText("Starting tun2proxy — administrator approval required..."));
        QString sudoErr2;
        if (m_proc->ensureTunSudoers(bin2, sudoErr2))
            appendLog(trText("Password-less TUN helper is ready."));
        else
            appendLog(trText("TUN helper setup failed (%1); continuing with per-launch prompt.").arg(sudoErr2));
        QString pamErr2;
        if (!m_proc->ensurePamTid(pamErr2))
            appendLog(trText("Enabling Touch ID for sudo failed (%1).").arg(pamErr2));
        const int port = (m_usePsiphon && m_proc->psiphonRunning()) ? RegionCatalog::kPsiphonSocksPort
                                                                    : RegionCatalog::kXraySocksPort;
        QString err2;
        if (!m_proc->startTun2Proxy(bin2, port, supportDir() + QStringLiteral("/tun-core.log"), err2)) {
            appendLog(trText("tun2proxy failed to start: %1").arg(err2));
            return false;
        }
        QFile pidFile2(supportDir() + QStringLiteral("/tun.pid"));
        if (pidFile2.open(QIODevice::WriteOnly | QIODevice::Truncate))
            pidFile2.write(QByteArray::number(m_proc->tunPid()));
        appendLog(trText("TUN mode on (tun2proxy)."));
        applyTunInterfaceDns();
        return true;
    }
    const QString cfgPath = supportDir() + QStringLiteral("/tun-pre-config.json");
    const QJsonObject cfg = SingBoxConfigBuilder::buildTun(RegionCatalog::kXraySocksPort,
                                                           RegionCatalog::kPsiphonSocksPort,
                                                           RegionCatalog::kTunApiPort,
                                                           defaultInterfaceName());
    QFile f(cfgPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        appendLog(trText("Cannot write TUN config."));
        return false;
    }
    f.write(QJsonDocument(cfg).toJson(QJsonDocument::Indented));
    f.close();

    appendLog(trText("Starting TUN core — administrator approval required..."));
    // One-time setup (first TUN use only): installs the root-owned sing-box
    // copy + NOPASSWD sudoers rule so later TUN start/stop never prompt.
    // On failure we simply fall back to the per-launch elevated path.
    QString sudoErr;
    if (m_proc->ensureTunSudoers(bin, sudoErr))
        appendLog(trText("Password-less TUN helper is ready."));
    else
        appendLog(trText("TUN helper setup failed (%1); continuing with per-launch prompt.").arg(sudoErr));
    QString pamErr;
    if (!m_proc->ensurePamTid(pamErr))
        appendLog(trText("Enabling Touch ID for sudo failed (%1).").arg(pamErr));
    QString err;
    if (!m_proc->startTun(bin, cfgPath, supportDir() + QStringLiteral("/tun-core.log"), err)) {
        appendLog(trText("TUN failed to start: %1").arg(err));
        return false;
    }
    QFile pidFile(supportDir() + QStringLiteral("/tun.pid"));
    if (pidFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
        pidFile.write(QByteArray::number(m_proc->tunPid()));
    appendLog(trText("TUN mode on — all system traffic is tunnelled."));
    applyTunInterfaceDns();
    applyTunSelector();
    return true;
}

void AppController::applyTunSelector(bool restartTun2Proxy)
{
    if (!m_proc->tunRunning())
        return;
    if (m_tunEngine == QStringLiteral("tun2proxy")) {
        // No runtime selector in tun2proxy: restart it aimed at the current
        // upstream (engine SOCKS vs Psiphon SOCKS).
        if (restartTun2Proxy && !m_tunTransition) {
            m_tunTransition = true;
            m_proc->stopTun();
            QFile::remove(supportDir() + QStringLiteral("/tun.pid"));
            startTunPreCore();
            m_tunTransition = false;
        }
        return;
    }
    const QByteArray name = (m_usePsiphon && m_proc->psiphonRunning())
                                ? QByteArrayLiteral("psiphon")
                                : QByteArrayLiteral("engine");
    auto send = [this, name]() {
        auto *nam = new QNetworkAccessManager(this);
        QNetworkRequest req(QUrl(QStringLiteral("http://127.0.0.1:%1/proxies/proxy")
                                    .arg(RegionCatalog::kTunApiPort)));
        req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        QJsonObject body;
        body.insert(QStringLiteral("name"), QString::fromLatin1(name));
        auto *reply = nam->put(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
        connect(reply, &QNetworkReply::finished, nam, [nam, reply]() {
            reply->deleteLater();
            nam->deleteLater();
        });
    };
    send();
    QTimer::singleShot(1500, this, send);
}

void AppController::setTunEngine(const QString &engine)
{
    const QString normalized = (engine == QStringLiteral("tun2proxy")) ? engine : QStringLiteral("singbox");
    if (m_tunEngine == normalized || m_tunTransition)
        return;
    const QString old = m_tunEngine;
    m_tunEngine = normalized;
    m_settings.setTunEngine(normalized);
    appendLog(trText("Tunnel engine: %1").arg(normalized));
    if (m_proc->tunRunning()) {
        m_tunTransition = true;
        m_proc->stopTun();
        QFile::remove(supportDir() + QStringLiteral("/tun.pid"));
        if (!startTunPreCore()) {
            m_tunEngine = old;
            m_settings.setTunEngine(old);
            startTunPreCore();
        }
        m_tunTransition = false;
    }
    updateStatus();
    emit uiStateChanged();
}

void AppController::setTunMode(bool on)
{
    if (m_tunMode == on || m_tunTransition)
        return;
    m_tunTransition = true;
    m_tunMode = on;
    m_settings.setTunMode(on);
    if (on) {
        appendLog(trText("TUN mode on."));
        if (m_proxyApplied)
            applyProxy(false);
        if (m_proc->xrayRunning() && !m_proc->tunRunning()) {
            // Live switch: the running engine was started without the TUN
            // interface bind, so its egress would loop through the utun.
            // Rewrite its config (writeCoreConfig injects the bind while
            // m_tunMode) and restart it — and Psiphon behind it — first.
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
            if (!restarted || !startTunPreCore()) {
                // Roll back: never leave the user on a direct connection
                // with the system proxy removed and no tunnel.
                m_tunMode = false;
                m_settings.setTunMode(false);
                if (m_proc->tunRunning()) {
                    m_proc->stopTun();
                    QFile::remove(supportDir() + QStringLiteral("/tun.pid"));
                }
                if (m_proc->xrayRunning() && !m_proxyApplied)
                    applyProxy(true);
                emit errorOccurred(trText("Failed to enable TUN; reverted to system proxy."));
            }
        }
    } else {
        appendLog(trText("TUN mode off — back to system proxy."));
        if (m_proc->tunRunning()) {
            m_proc->stopTun();
            QFile::remove(supportDir() + QStringLiteral("/tun.pid"));
        }
        removeTunInterfaceDns();
        restoreTunDnsServers(true);
        if (m_proc->xrayRunning() && !m_proxyApplied)
            applyProxy(true);
    }
    m_tunTransition = false;
    updateStatus();
    emit uiStateChanged();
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

    if (m_tunMode && !startTunPreCore()) {
        appendLog(trText("Connection aborted without TUN; engine stopped."));
        m_proc->stopAll();
        updateStatus();
        return;
    }

    appendLog(trText("Engine connected — now pick a Psiphon region from the list."));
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
    m_tunTransition = true;
    if (m_proc->xrayRunning() || m_proc->psiphonRunning()) {
        appendLog(trText("Disconnecting..."));
        // Disconnecting also turns the TUN switch off (persisted), so the
        // next Connect starts in system-proxy mode instead of silently
        // re-enabling the tunnel.
        if (m_tunMode) {
            m_tunMode = false;
            m_settings.setTunMode(false);
        }
        m_proc->stopAll();
        QFile::remove(supportDir() + QStringLiteral("/tun.pid"));
        removeTunInterfaceDns();
        restoreTunDnsServers(true);
        m_activePsiphonRegion = -1;
        if (m_proxyApplied)
            applyProxy(false);
            updateStatus();
        m_tunTransition = false;
        return;
    }
    startAll();
    if (m_tunMode) {
        if (m_proxyApplied)
            applyProxy(false); // TUN replaces the system proxy; never both
    } else if (m_proc->xrayRunning()) {
        applyProxy(true);
    }
    updateStatus();
    m_tunTransition = false;
}

// ---------------- QML-facing API ----------------

QVariantList AppController::configRows() const
{
    QVariantList rows;
    int flat = 0;
    for (int e = 0; e < m_entries.size(); ++e) {
        const LibraryEntry &entry = m_entries.at(e);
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
            const bool collapsed = m_collapsedSubUrls.contains(entry.url);
            g.insert(QStringLiteral("collapsed"), collapsed);
            rows.append(g);
            for (const QString &link : entry.links) {
                QVariantMap m;
                const QString suffix = flat < m_configPingSuffixes.size() ? m_configPingSuffixes.at(flat) : QString();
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
            const QString suffix = flat < m_configPingSuffixes.size() ? m_configPingSuffixes.at(flat) : QString();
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
    const int newFlat = m_links.size();
    LibraryEntry e;
    e.isSubscription = false;
    e.payload = payload;
    m_entries.append(e);
    m_suppressConfigRestart = true;
    rebuildTree(newFlat);
    m_suppressConfigRestart = false;
    m_selectedFlat = newFlat;
    onConfigChanged();
    saveAllSettings();
    appendLog(trText("Single config added."));
    updateStatus();
    return true;
}

void AppController::selectConfig(int flatIndex)
{
    if (flatIndex >= 0 && flatIndex < m_links.size()) {
        m_selectedFlat = flatIndex;
        onConfigChanged();
    }
}

void AppController::pingConfig(int flatIndex)
{
    if (flatIndex < 0 || flatIndex >= m_links.size())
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
    if (entryIndex < 0 || entryIndex >= m_entries.size() || !m_entries.at(entryIndex).isSubscription)
        return;
    const QString url = m_entries.at(entryIndex).url;
    if (m_collapsedSubUrls.contains(url))
        m_collapsedSubUrls.remove(url);
    else
        m_collapsedSubUrls.insert(url);
    emit uiStateChanged();
}

void AppController::updateSubscriptionEntry(int entryIndex)
{
    if (entryIndex < 0 || entryIndex >= m_entries.size() || !m_entries.at(entryIndex).isSubscription)
        return;
    m_pendingUpdateEntry = entryIndex;
    startSubscriptionFetch(m_entries.at(entryIndex).url);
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
