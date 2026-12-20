#include "mainwindow.h"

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
#include <QMessageBox>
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
#include "PsiphonConfigBuilder.h"
#include "RegionCatalog.h"
#include "SingBoxConfigBuilder.h"
#include "SubscriptionManager.h"
#include "SystemProxy.h"
#include "XrayConfigBuilder.h"

namespace {
const int kConfigPingTimeoutMs = 5000;
const int kRegionPingTimeoutMs = 10000;
const int kPingTestSocksPort = 18123;
QColor pingColorForMs(qint64 ms)
{
    return ms < 300 ? QColor(22, 163, 74) : (ms < 1000 ? QColor(217, 119, 6) : QColor(220, 38, 38));
}
} // namespace

bool MainWindow::isXrayRunning() const
{
    return m_proc && m_proc->xrayRunning();
}

bool MainWindow::isPsiphonRunning() const
{
    return m_proc && m_proc->psiphonRunning();
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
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

    ui.setupUi(this);
    ui.verticalLayout->setStretchFactor(ui.logEdit, 3);
    ui.verticalLayout->setStretchFactor(ui.configTree, 2);
    for (QPushButton *b : {ui.addBtn, ui.pingBtn, ui.pingAllBtn, ui.pingRegionBtn, ui.connectBtn})
        b->setFixedHeight(32);
    setLayoutDirection(m_lang == AppLanguage::Fa ? Qt::RightToLeft : Qt::LeftToRight);
    setWindowTitle(QStringLiteral("PsiphonOverXray"));

    for (int i = 0; i < RegionCatalog::count(); ++i) {
        auto *it = new QTreeWidgetItem(ui.regionList);
        it->setText(0, QStringLiteral("%1 %2").arg(RegionCatalog::flagAt(i), RegionCatalog::codeAt(i)));
        it->setData(0, Qt::UserRole, RegionCatalog::codeAt(i));
    }
    ui.regionList->setEnabled(false);
    m_regionPingTexts.assign(RegionCatalog::count(), QString());
    m_regionPingColors.assign(RegionCatalog::count(), QStringLiteral("#9ca3af"));
    ui.psiphonSwitch->setChecked(m_usePsiphon);
    ui.regionList->header()->setStretchLastSection(false);
    ui.regionList->setColumnWidth(0, 220);
    ui.regionList->setColumnWidth(1, 110);
    ui.regionList->setHeaderHidden(false);
    ui.configTree->header()->setStretchLastSection(false);
    ui.configTree->setColumnWidth(0, 520);
    ui.configTree->setColumnWidth(1, 110);
    ui.configTree->setHeaderHidden(false);

    connect(m_subMgr, &SubscriptionManager::linksReady, this, &MainWindow::onLinksReady);
    connect(m_subMgr, &SubscriptionManager::fetchFailed, this, &MainWindow::onFetchFailed);
    connect(m_proc, &ProcessManager::output, this, &MainWindow::appendLog);
    connect(m_proc, &ProcessManager::stateChanged, this, [this]() { updateStatus(); });
    connect(m_proc, &ProcessManager::connectedRegion, this, &MainWindow::onConnectedRegion);

    connect(ui.pingBtn, &QPushButton::clicked, this, &MainWindow::pingSelected);
    connect(ui.pingAllBtn, &QPushButton::clicked, this, &MainWindow::pingAll);
    connect(ui.configTree, &QTreeWidget::currentItemChanged, this,
            [this](QTreeWidgetItem *, QTreeWidgetItem *) { onConfigChanged(); });
    ui.configTree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui.configTree, &QTreeWidget::customContextMenuRequested, this, &MainWindow::onConfigContextMenu);
    connect(ui.regionList, &QTreeWidget::currentItemChanged, this,
            [this](QTreeWidgetItem *current, QTreeWidgetItem *) {
                if (current)
                    onRegionChanged(ui.regionList->indexOfTopLevelItem(current));
            });
    connect(ui.regionList, &QTreeWidget::itemClicked, this,
            [this](QTreeWidgetItem *item, int) { onRegionChanged(ui.regionList->indexOfTopLevelItem(item)); });
    ui.regionList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui.regionList, &QListWidget::customContextMenuRequested, this, &MainWindow::onRegionContextMenu);
    connect(ui.psiphonSwitch, &QCheckBox::toggled, this, &MainWindow::onPsiphonSwitchChanged);
    connect(ui.pingRegionBtn, &QPushButton::clicked, this,
            [this]() { pingRegionRow(currentRegionRow()); });
    connect(ui.connectBtn, &QPushButton::clicked, this, &MainWindow::toggleConnection);
    connect(ui.langFaAction, &QAction::triggered, this, [this]() { setLanguage(AppLanguage::Fa); });
    connect(ui.langEnAction, &QAction::triggered, this, [this]() { setLanguage(AppLanguage::En); });
    connect(ui.aboutAction, &QAction::triggered, this, [this]() { showAbout(); });

    auto *langGroup = new QActionGroup(this);
    langGroup->addAction(ui.langFaAction);
    langGroup->addAction(ui.langEnAction);
    langGroup->setExclusive(true);

    // "Add" button menu: subscription or single config
    m_addBtn = ui.addBtn;
    auto *addMenu = new QMenu(this);
    m_addSubAction = addMenu->addAction(QString(), this, [this]() { showAddSubscriptionDialog(); });
    m_addSingleAction = addMenu->addAction(QString(), this, [this]() { showSingleConfigDialog(); });
    m_addBtn->setMenu(addMenu);

    // Tray (menu-bar) icon
    m_net = new QNetworkAccessManager(this);
    m_net->setProxy(QNetworkProxy(QNetworkProxy::Socks5Proxy, QStringLiteral("127.0.0.1"),
                                  RegionCatalog::kPsiphonSocksPort));
    connect(m_net, &QNetworkAccessManager::finished, this, &MainWindow::onRegionPingFinished);

    m_pingProc = new QProcess(this);
    m_pingProc->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_pingProc, &QProcess::readyReadStandardOutput, this, [this]() {
        appendLog(QStringLiteral("[ping] ") + QString::fromUtf8(m_pingProc->readAllStandardOutput()).trimmed());
    });
    m_pingNet = new QNetworkAccessManager(this);
    m_pingNet->setProxy(QNetworkProxy(QNetworkProxy::Socks5Proxy, QStringLiteral("127.0.0.1"),
                                      kPingTestSocksPort));
    connect(m_pingNet, &QNetworkAccessManager::finished, this,
            [this](QNetworkReply *reply) { onConfigPingDone(reply); });

    m_net = new QNetworkAccessManager(this);
    m_net->setProxy(QNetworkProxy(QNetworkProxy::Socks5Proxy, QStringLiteral("127.0.0.1"),
                                  RegionCatalog::kPsiphonSocksPort));
    connect(m_net, &QNetworkAccessManager::finished, this, &MainWindow::onRegionPingFinished);

    m_statusConnLabel = new QLabel(this);
    m_statusProxyLabel = new QLabel(this);
    m_statusPsiphonLabel = new QLabel(this);
    ui.statusBar->addPermanentWidget(m_statusConnLabel);
    ui.statusBar->addPermanentWidget(m_statusProxyLabel);
    ui.statusBar->addPermanentWidget(m_statusPsiphonLabel);

    m_tray = new QSystemTrayIcon(makeTrayIcon(), this);
    m_tray->setToolTip(QStringLiteral("PsiphonOverXray v") + QStringLiteral(APP_VERSION));
    auto *trayMenu = new QMenu(this);
    m_showAction = trayMenu->addAction(QString(), this, [this]() { showQmlWindow(); });
    trayMenu->addSeparator();
    m_quitAction = trayMenu->addAction(QString(), this, [this]() { quitApp(); });
    m_tray->setContextMenu(trayMenu);
    connect(m_tray, &QSystemTrayIcon::activated, this, &MainWindow::trayActivated);
    m_tray->show();
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() { shutdownCleanly(); });
    connect(qGuiApp, &QGuiApplication::paletteChanged, this,
            [this](const QPalette &) { updateStatusStyle(); });
    updateStatusStyle();

    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this]() { updateStatus(); });
    timer->start(1000);

    // Apply persisted library + selections (programmatic changes must not restart processes)
    m_suppressConfigRestart = true;
    loadLibrary(saved);
    const int codeIdx = saved.regionCode.isEmpty() ? -1 : RegionCatalog::indexOfCode(saved.regionCode);
    const int wantRow = codeIdx >= 0 ? codeIdx : saved.regionIndex;
    if (wantRow >= 0 && wantRow < ui.regionList->topLevelItemCount())
        ui.regionList->setCurrentItem(ui.regionList->topLevelItem(wantRow));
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
    }

    retranslateUi();
    onRegionChanged(currentRegionRow());
    applyPsiphonVisibility();
    if (!m_links.isEmpty())
        appendLog(trText("کانفیگ‌های ذخیره‌شده بارگذاری شدند.", "Saved configs loaded."));
    updateStatus();
}

MainWindow::~MainWindow()
{
    stopAll();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_quitting) {
        QMainWindow::closeEvent(event);
        return;
    }
    hide();
    event->ignore();
    if (m_tray && m_tray->isVisible() && !m_trayHintShown) {
        m_trayHintShown = true;
        m_tray->showMessage(QStringLiteral("PsiphonOverXray"),
                            trText("برنامه در ترِی در حال اجرا باقی ماند. برای خروج کامل، از منوی ترِی گزینهٔ «خروج کامل» را بزنید.",
                                   "App minimized to tray. Use the tray menu's \"Quit Completely\" to exit fully."),
                            QSystemTrayIcon::Information, 3000);
    }
}

void MainWindow::trayActivated(QSystemTrayIcon::ActivationReason reason)
{
    if (reason == QSystemTrayIcon::DoubleClick || reason == QSystemTrayIcon::Trigger)
        showQmlWindow();
}

void MainWindow::quitApp()
{
    m_quitting = true;
    shutdownCleanly();
    qApp->quit();
}

void MainWindow::shutdownCleanly()
{
    m_quitting = true;
    m_proc->stopAll();
    restoreTunDnsServers(true);
    if (m_proxyApplied) {
        QString err;
        if (SystemProxy::remove(err))
            m_proxyApplied = false;
    }
    hide();
}

QIcon MainWindow::makeTrayIcon() const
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

QString MainWindow::supportDir() const
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(dir);
    return dir;
}

QString MainWindow::regionDir(int regionIndex) const
{
    return supportDir() + QDir::separator() + QStringLiteral("psiphon-") +
           RegionCatalog::codeAt(regionIndex).toLower();
}


int MainWindow::currentRegionRow() const
{
    auto *item = ui.regionList ? ui.regionList->currentItem() : nullptr;
    return item ? ui.regionList->indexOfTopLevelItem(item) : -1;
}

int MainWindow::currentProxyPort() const
{
    return m_proc->psiphonRunning() ? RegionCatalog::kPsiphonSocksPort : RegionCatalog::kXraySocksPort;
}

int MainWindow::selectedFlatIndex() const
{
    auto *item = ui.configTree ? ui.configTree->currentItem() : nullptr;
    if (!item || !item->data(0, Qt::UserRole).isValid())
        return -1;
    return item->data(0, Qt::UserRole).toInt();
}

QString MainWindow::displayNameForLink(const QString &link)
{
    const QUrl u(link);
    const QString remark = LinkConverter::percentDecode(u.fragment());
    if (!remark.isEmpty())
        return remark;
    return QStringLiteral("%1://%2:%3").arg(u.scheme(), u.host(), QString::number(u.port()));
}

QString MainWindow::displayNameForEntry(const QString &payload) const
{
    const QString t = payload.trimmed();
    if (!t.startsWith(QLatin1Char('{')))
        return displayNameForLink(t);
    const QJsonDocument doc = QJsonDocument::fromJson(t.toUtf8());
    if (!doc.isObject())
        return trText("کانفیگ JSON تکی", "Single JSON config");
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
            return trText("کانفیگ JSON تکی", "Single JSON config");
        return QStringLiteral("%1://%2:%3").arg(name, addr, QString::number(port));
    };
    if (!obs.isEmpty())
        return summarize(obs.first().toObject());
    if (root.contains(QStringLiteral("protocol")) || root.contains(QStringLiteral("type")))
        return summarize(root);
    return trText("کانفیگ JSON تکی", "Single JSON config");
}

void MainWindow::rebuildTree(int restoreFlatIndex)
{
    ui.configTree->clear();
    m_flatItems.clear();
    m_links.clear();

    for (const LibraryEntry &e : m_entries) {
        if (e.isSubscription) {
            const QString host = QUrl(e.url).host();
            const QString title = host.isEmpty()
                ? trText("اشتراک", "Subscription")
                : QStringLiteral("🌐 %1 (%2)").arg(host, QString::number(e.links.size()));
            auto *top = new QTreeWidgetItem(ui.configTree);
            top->setText(0, title);
            top->setFlags(Qt::ItemIsEnabled); // group header: not selectable
            for (const QString &link : e.links) {
                auto *child = new QTreeWidgetItem(top);
                const int flat = m_links.size();
                child->setText(0, QStringLiteral("%1%2").arg(flat == restoreFlatIndex ? QStringLiteral("✓ ") : QString(),
                                                            displayNameForEntry(link)));
                child->setData(0, Qt::UserRole, flat);
                m_links.append(link);
                m_flatItems.append(child);
            }
            top->setExpanded(true);
        } else {
            auto *item = new QTreeWidgetItem(ui.configTree);
            const int flat = m_links.size();
            item->setText(0, QStringLiteral("%1%2").arg(flat == restoreFlatIndex ? QStringLiteral("✓ ") : QString(),
                                                        displayNameForEntry(e.payload)));
            item->setData(0, Qt::UserRole, flat);
            m_links.append(e.payload);
            m_flatItems.append(item);
        }
    }

    m_configPingSuffixes.assign(m_links.size(), QString());
    if (restoreFlatIndex >= 0 && restoreFlatIndex < m_flatItems.size())
        ui.configTree->setCurrentItem(m_flatItems.at(restoreFlatIndex));
}

void MainWindow::persistLibrary()
{
    QJsonArray arr;
    for (const LibraryEntry &e : m_entries) {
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

void MainWindow::loadLibrary(const AppSettingsData &saved)
{
    m_entries.clear();
    QSettings settings;
    const QString json = settings.value(QStringLiteral("libraryEntries")).toString();
    bool loaded = false;
    if (!json.isEmpty()) {
        const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
        if (doc.isArray()) {
            for (const QJsonValue &v : doc.array()) {
                const QJsonObject o = v.toObject();
                LibraryEntry e;
                if (o.value(QStringLiteral("type")).toString() == QStringLiteral("subscription")) {
                    e.isSubscription = true;
                    e.url = o.value(QStringLiteral("url")).toString();
                    for (const QJsonValue &lv : o.value(QStringLiteral("links")).toArray())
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

void MainWindow::saveAllSettings()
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

void MainWindow::applyLanguage()
{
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
            if (ui.logEdit)
                appendLog(QStringLiteral("Warning: psiphonoverxray_fa.qm not loaded; using English source strings."));
        }
    }
    // QML qsTr() bindings only re-evaluate when the engine retranslates;
    // without this, most of the QML page keeps the old language after a switch.
    if (m_qmlEngine)
        m_qmlEngine->retranslate();
}

void MainWindow::setThemeMode(const QString &mode)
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

void MainWindow::setLanguage(AppLanguage lang)
{
    m_lang = lang;
    m_settings.setLanguage(languageToString(m_lang));
    applyLanguage();
    setLayoutDirection(m_lang == AppLanguage::Fa ? Qt::RightToLeft : Qt::LeftToRight);
    retranslateUi();
    updateStatus();
}

void MainWindow::retranslateUi()
{
    setWindowTitle(QStringLiteral("PsiphonOverXray"));
    ui.versionLabel->setText(QStringLiteral("v") + QStringLiteral(APP_VERSION));
    ui.titleLabel->setText(trText("PsiphonOverXray — اتصال از طریق سایفون روی Xray",
                                 "PsiphonOverXray — Psiphon over Xray"));
    ui.addBtn->setText(trText("افزودن ＋", "Add ＋"));
    if (m_addSubAction)
        m_addSubAction->setText(trText("اشتراک (Subscription)", "Subscription"));
    if (m_addSingleAction)
        m_addSingleAction->setText(trText("کانفیگ تکی (Single config)", "Single config"));
    ui.configLabel->setText(trText("کانفیگ‌ها:", "Configs:"));
    ui.pingBtn->setText(trText("پینگ انتخاب‌شده", "Ping selected"));
    ui.pingAllBtn->setText(trText("پینگ همه", "Ping all"));
    ui.pingRegionBtn->setText(trText("پینگ ریجن انتخاب‌شده", "Ping selected region"));
    ui.configTree->setHeaderLabels({trText("کانفیگ", "Config"), trText("پینگ", "Ping")});
    ui.regionList->setHeaderLabels({trText("ریجن", "Region"), trText("پینگ", "Ping")});
    ui.regionLabel->setText(trText("ریجن سایفون:", "Psiphon region:"));
    ui.psiphonSwitch->setText(trText("سایفون", "Psiphon"));
    ui.connectBtn->setText(trText("اتصال", "Connect"));
    if (m_showAction)
        m_showAction->setText(trText("نمایش برنامه", "Show window"));
    if (m_quitAction)
        m_quitAction->setText(trText("خروج کامل", "Quit completely"));
    if (ui.settingsMenu)
        ui.settingsMenu->setTitle(trText("تنظیمات", "Settings"));
    if (ui.langMenu)
        ui.langMenu->setTitle(trText("زبان", "Language"));
    if (ui.aboutAction)
        ui.aboutAction->setText(trText("درباره اپلیکیشن", "About"));
    if (ui.langFaAction)
        ui.langFaAction->setChecked(m_lang == AppLanguage::Fa);
    if (ui.langEnAction)
        ui.langEnAction->setChecked(m_lang == AppLanguage::En);
    updatePortLabel();
}

void MainWindow::updatePortLabel()
{
    if (m_proc->psiphonRunning()) {
        ui.portLabel->setText(trText("SOCKS سایفون: 127.0.0.1:%1", "Psiphon SOCKS: 127.0.0.1:%1")
                                  .arg(RegionCatalog::kPsiphonSocksPort));
    } else {
        ui.portLabel->setText(trText("SOCKS مستقیم Xray: 127.0.0.1:%1", "Direct Xray SOCKS: 127.0.0.1:%1")
                                  .arg(RegionCatalog::kXraySocksPort));
    }
}

void MainWindow::onRegionChanged(int index)
{
    if (index < 0)
        return;
    m_settings.setRegion(index, RegionCatalog::codeAt(index));
    updatePortLabel();
    if (m_suppressRegionRestart)
        return;
    if (m_proc->xrayRunning() && (!m_proc->psiphonRunning() || index != m_activePsiphonRegion))
        startPsiphonForRegion(index);
}

bool MainWindow::startPsiphonForRegion(int index)
{
    if (index < 0 || index >= RegionCatalog::count())
        return false;
    const QString bin = m_proc->findBinary(QStringLiteral("psiphon-tunnel-core"));
    if (bin.isEmpty()) {
        appendLog(trText("باینری سایفون پیدا نشد.", "Psiphon binary not found."));
        return false;
    }
    const QString base = regionDir(index);
    QDir().mkpath(base);
    const QString cfg = base + QStringLiteral("/psiphon.config");
    if (!writePsiphonConfigFile(index, cfg)) {
        appendLog(trText("نوشتن کانفیگ سایفون ناموفق بود.", "Failed to write Psiphon config."));
        return false;
    }
    appendLog(trText("شروع سایفون %1 روی پورت SOCKS %2 ...", "Starting Psiphon %1 on SOCKS port %2...")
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

void MainWindow::pingRegionRow(int row)
{
    if (row < 0 || row >= RegionCatalog::count())
        return;
    if (!m_proc->xrayRunning()) {
        appendLog(trText("اول اتصال Xray را وصل کن.", "Connect Xray first."));
        return;
    }
    if (m_regionPingInProgress) {
        appendLog(trText("تست پینگ در حال انجام است.", "Ping test already in progress."));
        return;
    }
    m_regionPingInProgress = true;
    m_regionPingTarget = row;
    m_regionPingRestore = m_proc->psiphonRunning() ? m_activePsiphonRegion : -1;
    appendLog(trText("در حال تست ریجن %1 ...", "Testing region %1 ...").arg(RegionCatalog::codeAt(row)));

    m_suppressRegionRestart = true;
    ui.regionList->setCurrentItem(ui.regionList->topLevelItem(row));
    m_suppressRegionRestart = false;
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

void MainWindow::onRegionPingFinished(QNetworkReply *reply)
{
    const qint64 ms = m_regionPingTimer.elapsed();
    const bool ok = reply->error() == QNetworkReply::NoError;
    const bool timedOut = !ok && (reply->error() == QNetworkReply::TimeoutError || ms >= kRegionPingTimeoutMs);
    reply->deleteLater();
    const int row = m_regionPingTarget;
    if (row >= 0 && row < RegionCatalog::count()) {
        const QString result = ok ? trText("%1ms", "%1 ms").arg(ms)
                                  : (timedOut ? trText("تایم‌اوت", "Timeout") : trText("ناموفق", "Failed"));
        if (row >= m_regionPingTexts.size()) {
            m_regionPingTexts.resize(RegionCatalog::count());
            m_regionPingColors.resize(RegionCatalog::count());
        }
        m_regionPingTexts[row] = result;
        m_regionPingColors[row] = (ok ? pingColorForMs(ms) : QColor(220, 38, 38)).name();
        emit uiStateChanged();
        if (auto *item = ui.regionList->topLevelItem(row)) {
            item->setText(1, result);
            item->setForeground(1, ok ? pingColorForMs(ms) : QColor(220, 38, 38));
            QFont f = item->font(1);
            f.setBold(timedOut);
            item->setFont(1, f);
        }
        appendLog(trText("پینگ ریجن %1: %2", "Ping region %1: %2")
                      .arg(RegionCatalog::codeAt(row), result));
    }
    m_regionPingInProgress = false;
    if (!ok && row == m_autoPingedRegion)
        m_autoPingedRegion = -1;
    const int restore = m_regionPingRestore;
    m_regionPingTarget = -1;
    m_regionPingRestore = -1;
    if (restore >= 0 && restore != row && m_proc->psiphonRunning()) {
        m_suppressRegionRestart = true;
        ui.regionList->setCurrentItem(ui.regionList->topLevelItem(restore));
        m_suppressRegionRestart = false;
        startPsiphonForRegion(restore);
    }
    updateStatus();
}

void MainWindow::onRegionContextMenu(const QPoint &pos)
{
    auto *item = ui.regionList->itemAt(pos);
    if (!item)
        return;
    const int row = ui.regionList->indexOfTopLevelItem(item);
    QMenu menu(this);
    auto *pingAct = menu.addAction(trText("پینگ این ریجن", "Ping this region"));
    auto *chosen = menu.exec(ui.regionList->viewport()->mapToGlobal(pos));
    if (chosen == pingAct)
        pingRegionRow(row);
}

void MainWindow::refreshConfigLabels()
{
    const int sel = selectedFlatIndex();
    for (int i = 0; i < m_flatItems.size(); ++i) {
        QString label = QStringLiteral("%1%2").arg(i == sel ? QStringLiteral("✓ ") : QString(),
                                                   displayNameForEntry(m_links.at(i)));
        m_flatItems.at(i)->setText(0, label);
        const QString suffix = i < m_configPingSuffixes.size() ? m_configPingSuffixes.at(i) : QString();
        m_flatItems.at(i)->setText(1, suffix);
        if (!suffix.isEmpty()) {
            const bool isTimeout = suffix.contains(trText("تایم‌اوت", "Timeout"));
            QColor color = isTimeout ? QColor(220, 38, 38) : QColor(217, 119, 6);
            if (!isTimeout) {
                bool okNum = false;
                const qint64 parsed = suffix.split(QLatin1Char(' ')).first().toLongLong(&okNum);
                if (okNum)
                    color = pingColorForMs(parsed);
            }
            m_flatItems.at(i)->setForeground(1, color);
            QFont f = m_flatItems.at(i)->font(1);
            f.setBold(isTimeout);
            m_flatItems.at(i)->setFont(1, f);
        }
    }
}


void MainWindow::applyPsiphonVisibility()
{
    const bool on = m_usePsiphon;
    ui.regionList->setVisible(on);
    ui.portLabel->setVisible(on);
    ui.pingRegionBtn->setVisible(on);
}

void MainWindow::onPsiphonSwitchChanged(bool on)
{
    m_usePsiphon = on;
    m_settings.setUsePsiphon(on);
    if (on) {
        appendLog(trText("سایفون روشن شد — ریجن را انتخاب کن.", "Psiphon on — pick a region."));
        if (m_proc->xrayRunning())
            startPsiphonForRegion(currentRegionRow());
    } else {
        m_proc->stopPsiphon();
        m_activePsiphonRegion = -1;
        m_autoPingedRegion = -1;
        applyTunSelector(true); // TUN traffic back to the engine directly
        if (m_proxyApplied)
            applyProxy(true);
        appendLog(trText("سایفون خاموش شد — خروجی مستقیم موتور.", "Psiphon off — direct engine output."));
    }
    applyPsiphonVisibility();
    updateStatus();
}

void MainWindow::updateStatusStyle()
{
    const QColor bg = palette().color(QPalette::Window);
    const bool dark = bg.lightness() < 128;
    ui.statusLabel->setStyleSheet(
        dark ? QStringLiteral("font-weight: bold; padding: 8px; background: #1f2937; color: #e5e7eb; border: 1px solid #374151; border-radius: 8px;")
             : QStringLiteral("font-weight: bold; padding: 8px; background: #eef2ff; color: #111827; border: 1px solid #c7d2fe; border-radius: 8px;"));
}

void MainWindow::showAbout()
{
    QMessageBox::about(
        this, trText("درباره PsiphonOverXray", "About PsiphonOverXray"),
        trText("PsiphonOverXray\nنسخه %1\n\nسایفون روی Xray (VLESS) — ساخته‌شده با Qt، هستهٔ Xray و هستهٔ تونل Psiphon.",
               "PsiphonOverXray\nVersion %1\n\nPsiphon over Xray (VLESS) — built with Qt, Xray-core and Psiphon tunnel core.")
            .arg(QStringLiteral(APP_VERSION)));
}

void MainWindow::updateStatus()
{
    const bool xrayRunning = m_proc->xrayRunning();
    const bool psiphonRunning = m_proc->psiphonRunning();
    if (!psiphonRunning)
        m_activePsiphonRegion = -1;
    ui.regionList->setEnabled(xrayRunning);
    ui.pingRegionBtn->setEnabled(xrayRunning);
    const QString code = RegionCatalog::codeAt(currentRegionRow());
    const QString proxyState = m_proxyApplied ? trText("فعال", "active") : trText("غیرفعال", "off");
    const QString on = trText("روشن", "on");
    const QString off = trText("خاموش", "off");
    ui.connectBtn->setText((xrayRunning || psiphonRunning)
                               ? trText("قطع اتصال", "Disconnect")
                               : trText("اتصال", "Connect"));
    if (!psiphonRunning) {
        ui.statusLabel->setText(
            trText("حالت اتصال: مستقیم با Xray | Xray: %1 (SOCKS %2) | پروکسی سیستم: %3",
                   "Connection mode: Direct Xray | Xray: %1 (SOCKS %2) | System proxy: %3")
                .arg(xrayRunning ? on : off)
                .arg(RegionCatalog::kXraySocksPort)
                .arg(proxyState));
    } else {
        ui.statusLabel->setText(
            trText("حالت اتصال: از طریق سایفون (%1) | Xray: %2 | سایفون: %3 (SOCKS %4) | پروکسی سیستم: %5",
                   "Connection mode: Via Psiphon (%1) | Xray: %2 | Psiphon: %3 (SOCKS %4) | System proxy: %5")
                .arg(code)
                .arg(xrayRunning ? on : off)
                .arg(psiphonRunning ? on : off)
                .arg(RegionCatalog::kPsiphonSocksPort)
                .arg(proxyState));
    }

    const QString engineName = m_engineName.isEmpty() ? QStringLiteral("Xray") : m_engineName;
    m_statusConnLabel->setText(xrayRunning
        ? trText("موتور: روشن (%1)", "Engine: on (%1)").arg(engineName)
        : trText("موتور: خاموش", "Engine: off"));
    m_statusConnLabel->setStyleSheet(xrayRunning ? QStringLiteral("color: #16a34a; font-weight: bold;")
                                                 : QStringLiteral("color: #9ca3af;"));
    m_statusProxyLabel->setText(m_proxyApplied
        ? trText("پروکسی سیستم: فعال (%1)", "System proxy: on (%1)").arg(m_appliedProxyPort)
        : trText("پروکسی سیستم: خاموش", "System proxy: off"));
    m_statusProxyLabel->setStyleSheet(m_proxyApplied ? QStringLiteral("color: #16a34a; font-weight: bold;")
                                                     : QStringLiteral("color: #9ca3af;"));
    if (!m_usePsiphon) {
        m_statusPsiphonLabel->setText(trText("سایفون: خاموش", "Psiphon: off"));
        m_statusPsiphonLabel->setStyleSheet(QStringLiteral("color: #9ca3af;"));
    } else if (psiphonRunning) {
        m_statusPsiphonLabel->setText(trText("سایفون: روشن (%1)", "Psiphon: on (%1)").arg(code));
        m_statusPsiphonLabel->setStyleSheet(QStringLiteral("color: #16a34a; font-weight: bold;"));
    } else {
        m_statusPsiphonLabel->setText(trText("سایفون: آماده — ریجن انتخاب کن", "Psiphon: ready — pick a region"));
        m_statusPsiphonLabel->setStyleSheet(QStringLiteral("color: #d97706; font-weight: bold;"));
    }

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

void MainWindow::appendLog(const QString &text)
{
    if (text.isEmpty())
        return;
    m_logText += text + QLatin1Char('\n');
    emit logChanged();
    if (ui.logEdit)
        ui.logEdit->appendPlainText(text);
}

void MainWindow::clearLog()
{
    m_logText.clear();
    emit logChanged();
    if (ui.logEdit)
        ui.logEdit->clear();
}

bool MainWindow::entryHostPort(const QString &payload, QString &host, int &port) const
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

void MainWindow::pingSelected()
{
    const int row = selectedFlatIndex();
    if (row < 0 || row >= m_links.size()) {
        appendLog(trText("اول یک کانفیگ از لیست انتخاب کن.", "Select a config from the list first."));
        return;
    }
    m_pingAllActive = false;
    m_pingEndRow = -1;
    startPingForRow(row);
}

void MainWindow::pingAll()
{
    if (m_links.isEmpty()) {
        appendLog(trText("لیست کانفیگ خالی است.", "The config list is empty."));
        return;
    }
    m_pingAllActive = true;
    m_pingNextRow = 0;
    m_pingEndRow = m_links.size() - 1;
    startPingForRow(0);
}

void MainWindow::stopPingTestProcess()
{
    if (m_pingProbe) {
        auto *probe = m_pingProbe;
        m_pingProbe = nullptr;
        probe->disconnect();
        probe->abort();
        probe->deleteLater();
    }
    if (m_pingProc && m_pingProc->state() != QProcess::NotRunning) {
        m_pingProc->terminate();
        if (!m_pingProc->waitForFinished(2000)) {
            m_pingProc->kill();
            m_pingProc->waitForFinished(3000);
        }
    }
}

void MainWindow::markConfigPingResult(int row, const QString &result, bool timedOut, bool ok, qint64 ms)
{
    if (row >= 0 && row < m_links.size()) {
        if (row >= m_configPingSuffixes.size())
            m_configPingSuffixes.resize(m_links.size());
        m_configPingSuffixes[row] = result;
        if (row < m_flatItems.size()) {
            auto *item = m_flatItems.at(row);
            item->setText(0, QStringLiteral("%1%2").arg(row == selectedFlatIndex() ? QStringLiteral("✓ ") : QString(),
                                                        displayNameForEntry(m_links.at(row))));
            item->setText(1, result);
            item->setForeground(1, ok ? pingColorForMs(ms) : QColor(220, 38, 38));
            QFont f = item->font(1);
            f.setBold(timedOut);
            item->setFont(1, f);
        }
    }
    appendLog(trText("پینگ %1: %2", "Ping %1: %2").arg(row + 1).arg(result));
    // The QML model is configRows (NOTIFY uiStateChanged): without this the
    // result is computed but never shown in the QML ping column.
    emit uiStateChanged();
}

void MainWindow::startPingForRow(int row)
{
    if (row < 0 || row >= m_links.size() ||
        (m_pingAllActive && m_pingEndRow >= 0 && row > m_pingEndRow)) {
        m_pingAllActive = false;
        m_pingEndRow = -1;
        appendLog(trText("پینگ همه تمام شد.", "Ping all finished."));
        return;
    }

    if (m_pingReply) {
        auto *old = m_pingReply;
        m_pingReply = nullptr;
        old->disconnect();
        old->abort();
        old->deleteLater();
    }
    stopPingTestProcess();

    auto fail = [this, row](bool timedOut) {
        const QString result = timedOut ? trText("تایم‌اوت", "Timeout") : trText("ناموفق", "Failed");
        markConfigPingResult(row, result, timedOut, false, 0);
        if (m_pingAllActive)
            startPingForRow(++m_pingNextRow);
    };

    const QString payload = m_links.at(row);
    QJsonObject outbound;
    CoreEngine engine = CoreEngine::Xray;
    QString err;
    const bool ok = payload.trimmed().startsWith(QLatin1Char('{'))
        ? LinkConverter::outboundFromJsonText(payload, engine, outbound, err)
        : LinkConverter::buildOutbound(payload, engine, outbound, err);
    if (!ok) {
        appendLog(trText("پینگ %1: %2", "Ping %1: %2").arg(row + 1).arg(err));
        fail(false);
        return;
    }

    if (m_tunMode)
        injectTunBind(outbound, engine);
    const bool sing = engine == CoreEngine::SingBox;
    const QJsonObject cfg = sing ? SingBoxConfigBuilder::build(outbound, kPingTestSocksPort)
                                 : XrayConfigBuilder::build(outbound, kPingTestSocksPort);
    const QString cfgPath = supportDir() + (sing ? QStringLiteral("/ping-singbox-config.json")
                                                  : QStringLiteral("/ping-xray-config.json"));
    {
        QFile f(cfgPath);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            fail(false);
            return;
        }
        f.write(QJsonDocument(cfg).toJson(QJsonDocument::Indented));
    }

    const QString binName = sing ? QStringLiteral("sing-box") : QStringLiteral("xray");
    const QString bin = m_proc->findBinary(binName);
    if (bin.isEmpty()) {
        appendLog(trText("باینری موتور تست پینگ (%1) پیدا نشد.", "Ping test engine binary (%1) not found.").arg(binName));
        fail(false);
        return;
    }

    m_pingCurrentRow = row;
    m_pingAttempts = 0;
    m_pingSuccesses = 0;
    m_pingBestMs = -1;
    m_pingTimedOut = false;
    m_pingProc->start(bin, sing ? QStringList{QStringLiteral("run"), QStringLiteral("-c"), cfgPath}
                                : QStringList{QStringLiteral("run"), QStringLiteral("-config"), cfgPath});
    if (!m_pingProc->waitForStarted(3000)) {
        fail(false);
        return;
    }

    appendLog(trText("در حال تست کانفیگ %1 ...", "Testing config %1 ...").arg(row + 1));
    // Do not fire the request right after spawn — poll the
    // SOCKS5 greeting until the test engine actually listens (Xray needs
    // ~100ms+; firing immediately gets ConnectionRefused and fails the ping).
    m_pingProbeTimer.start(); // deadline is per-row, not per probe retry
    startPingProbe();
}

void MainWindow::startPingProbe()
{
    if (m_pingProbe) {
        auto *old = m_pingProbe;
        m_pingProbe = nullptr;
        old->disconnect();
        old->abort();
        old->deleteLater();
    }
    auto *socket = new QTcpSocket(this);
    m_pingProbe = socket;
    connect(socket, &QTcpSocket::connected, this, [this, socket]() {
        socket->write(QByteArray("\x05\x01\x00", 3)); // VER, NMETHODS=1, NO-AUTH
    });
    connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
        const QByteArray data = socket->readAll();
        if (data.size() >= 2 && data.at(0) == '\x05') { // server selected NO-AUTH: ready
            socket->disconnect();
            socket->abort();
            socket->deleteLater();
            if (m_pingProbe == socket)
                m_pingProbe = nullptr;
            issuePingRequest();
        }
    });
    connect(socket, &QTcpSocket::errorOccurred, this, [this, socket](QAbstractSocket::SocketError) {
        if (m_pingProbe == socket) {
            m_pingProbe = nullptr;
            socket->deleteLater();
        }
        if (!m_pingProc || m_pingProc->state() != QProcess::Running ||
            m_pingProbeTimer.elapsed() >= kConfigPingTimeoutMs) {
            // Engine died or never came up: fail this row (chain continues).
            const int row = m_pingCurrentRow;
            if (row >= 0) {
                const QString result = trText("ناموفق", "Failed");
                markConfigPingResult(row, result, false, false, 0);
                if (m_pingAllActive)
                    startPingForRow(++m_pingNextRow);
            }
            return;
        }
        const int rowAtError = m_pingCurrentRow;
        QTimer::singleShot(50, this, [this, rowAtError]() {
            if (m_pingCurrentRow == rowAtError)
                startPingProbe();
        });
    });
    socket->connectToHost(QStringLiteral("127.0.0.1"), kPingTestSocksPort);
}

void MainWindow::issuePingRequest()
{
    ++m_pingAttempts;
    m_pingTimer.start();
    QNetworkRequest req(QUrl(QStringLiteral("https://www.gstatic.com/generate_204")));
    req.setTransferTimeout(kConfigPingTimeoutMs);
    req.setRawHeader("User-Agent", ("PsiphonOverXray/" + QStringLiteral(APP_VERSION)).toUtf8());
    m_pingReply = m_pingNet->get(req);
    if (m_pingReply->isFinished()) {
        // Finished synchronously inside get() (before assignment): handle now.
        auto *done = m_pingReply;
        m_pingReply = nullptr;
        onConfigPingDone(done);
    }
}

void MainWindow::onConfigPingDone(QNetworkReply *reply)
{
    if (!reply)
        return;
    if (m_pingReply && reply != m_pingReply)
        return; // stale reply from a superseded test
    m_pingReply = nullptr;
    const qint64 ms = m_pingTimer.elapsed();
    const bool ok = reply->error() == QNetworkReply::NoError;
    const bool timedOut = !ok && (reply->error() == QNetworkReply::TimeoutError || ms >= kConfigPingTimeoutMs);
    if (timedOut)
        m_pingTimedOut = true;
    const int row = m_pingCurrentRow;
    reply->deleteLater();

    // Two GETs through the proxy, keep the minimum
    // (the first one also warms DNS/TLS). One retry after a failure.
    if (ok) {
        if (m_pingBestMs < 0 || ms < m_pingBestMs)
            m_pingBestMs = ms;
        ++m_pingSuccesses;
        if (m_pingSuccesses < 2) {
            issuePingRequest();
            return;
        }
    } else if (m_pingSuccesses > 0) {
        // First GET succeeded, the warm-up second one blipped: keep the result.
    } else if (m_pingAttempts < 2) {
        const int rowAtFailure = m_pingCurrentRow;
        QTimer::singleShot(500, this, [this, rowAtFailure]() {
            if (m_pingCurrentRow == rowAtFailure && m_pingProc &&
                m_pingProc->state() == QProcess::Running)
                issuePingRequest();
        });
        return;
    }

    stopPingTestProcess();
    const bool success = m_pingSuccesses > 0;
    const qint64 best = success ? m_pingBestMs : 0;
    const QString result = success ? trText("%1ms", "%1 ms").arg(best)
                                   : (m_pingTimedOut ? trText("تایم‌اوت", "Timeout") : trText("ناموفق", "Failed"));
    markConfigPingResult(row, result, !success && m_pingTimedOut, success, best);
    if (m_pingAllActive)
        startPingForRow(++m_pingNextRow);
}

void MainWindow::showAddSubscriptionDialog()
{
    QDialog dlg(this);
    dlg.setWindowTitle(trText("افزودن اشتراک", "Add subscription"));
    auto *lay = new QVBoxLayout(&dlg);
    lay->addWidget(new QLabel(trText("لینک اشتراک:", "Subscription URL:"), &dlg));
    auto *edit = new QLineEdit(&dlg);
    edit->setPlaceholderText(QStringLiteral("https://example.com/sub/..."));
    lay->addWidget(edit);
    auto *btns = new QHBoxLayout();
    auto *addBtn = new QPushButton(trText("دریافت و افزودن", "Fetch & add"), &dlg);
    addBtn->setFixedHeight(32);
    auto *cancelBtn = new QPushButton(trText("لغو", "Cancel"), &dlg);
    cancelBtn->setFixedHeight(32);
    btns->addWidget(addBtn);
    btns->addWidget(cancelBtn);
    lay->addLayout(btns);
    connect(addBtn, &QPushButton::clicked, &dlg, [this, &dlg, edit]() {
        if (edit->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dlg, trText("لینک نامعتبر", "Invalid link"),
                                 trText("لطفاً یک لینک اشتراک معتبر وارد کنید.", "Please enter a valid subscription URL."));
            return;
        }
        dlg.accept();
    });
    connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted)
        return;
    startSubscriptionFetch(edit->text().trimmed());
}

void MainWindow::onConfigContextMenu(const QPoint &pos)
{
    auto *item = ui.configTree->itemAt(pos);
    if (!item)
        return;
    auto *topItem = item->parent() ? item->parent() : item;
    const int topIdx = ui.configTree->indexOfTopLevelItem(topItem);
    if (topIdx < 0 || topIdx >= m_entries.size())
        return;

    const bool isGroup = item->parent() == nullptr && m_entries.at(topIdx).isSubscription;
    QMenu menu(this);
    if (isGroup) {
        auto *updateAct = menu.addAction(trText("به‌روزرسانی اشتراک", "Update subscription"));
        auto *pingAct = menu.addAction(trText("پینگ همهٔ این اشتراک", "Ping all in this subscription"));
        auto *delAct = menu.addAction(trText("حذف اشتراک", "Delete subscription"));
        auto *chosen = menu.exec(ui.configTree->viewport()->mapToGlobal(pos));
        if (chosen == updateAct) {
            m_pendingUpdateEntry = topIdx;
            startSubscriptionFetch(m_entries.at(topIdx).url);
        } else if (chosen == pingAct) {
            int first = 0;
            for (int i = 0; i < topIdx; ++i)
                first += m_entries.at(i).isSubscription ? m_entries.at(i).links.size() : 1;
            m_pingAllActive = true;
            m_pingNextRow = first;
            m_pingEndRow = first + m_entries.at(topIdx).links.size() - 1;
            startPingForRow(first);
        } else if (chosen == delAct) {
            deleteSubscriptionGroup(topIdx);
        }
        return;
    }

    auto *pingAct = menu.addAction(trText("پینگ این کانفیگ", "Ping this config"));
    auto *delAct = menu.addAction(trText("حذف", "Delete"));
    auto *chosen = menu.exec(ui.configTree->viewport()->mapToGlobal(pos));
    const int flat = item->data(0, Qt::UserRole).toInt();
    if (chosen == pingAct) {
        m_pingAllActive = false;
        m_pingEndRow = -1;
        startPingForRow(flat);
    } else if (chosen == delAct) {
        deleteConfigAtFlat(flat);
    }
}

void MainWindow::deleteConfigAtFlat(int flat)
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
    for (const LibraryEntry &en : m_entries)
        newCount += en.isSubscription ? en.links.size() : 1;

    m_suppressConfigRestart = true;
    rebuildTree(-1);
    m_suppressConfigRestart = false;
    persistLibrary();

    if (newCount == 0) {
        saveAllSettings();
        m_proc->stopAll();
        appendLog(trText("کانفیگ حذف شد.", "Config deleted."));
        updateStatus();
        return;
    }
    const int target = qMax(0, qMin(prevFlat, newCount - 1));
    if (target < m_flatItems.size())
        ui.configTree->setCurrentItem(m_flatItems.at(target));
    saveAllSettings();
    appendLog(trText("کانفیگ حذف شد.", "Config deleted."));
    updateStatus();
}

void MainWindow::deleteSubscriptionGroup(int entryIndex)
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
    for (const LibraryEntry &en : m_entries)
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
        appendLog(trText("اشتراک حذف شد.", "Subscription deleted."));
        updateStatus();
        return;
    }
    if (targetFlat < m_flatItems.size())
        ui.configTree->setCurrentItem(m_flatItems.at(targetFlat));
    saveAllSettings();
    appendLog(trText("اشتراک حذف شد.", "Subscription deleted."));
    updateStatus();
}

void MainWindow::startSubscriptionFetch(const QString &urlText)
{
    const QUrl url(urlText);
    if (!url.isValid() || url.scheme().isEmpty()) {
        QMessageBox::warning(this, trText("لینک نامعتبر", "Invalid link"),
                             trText("لطفاً یک لینک اشتراک معتبر وارد کنید.", "Please enter a valid subscription URL."));
        return;
    }
    m_pendingSubUrl = urlText;
    m_lastSubscriptionUrl = urlText;
    m_settings.setSubscriptionUrl(urlText);
    m_addBtn->setEnabled(false);
    appendLog(trText("در حال دریافت اشتراک از سرور...", "Fetching subscription from server..."));
    m_subMgr->fetch(url);
}

void MainWindow::showSingleConfigDialog()
{
    QDialog dlg(this);
    dlg.setWindowTitle(trText("کانفیگ تکی", "Single config"));
    auto *lay = new QVBoxLayout(&dlg);
    lay->addWidget(new QLabel(trText("لینک URI یا JSON کانفیگ Xray/sing-box:", "URI link or Xray/sing-box JSON config:"), &dlg));
    auto *edit = new QPlainTextEdit(&dlg);
    edit->setMinimumHeight(110);
    lay->addWidget(edit);
    auto *btns = new QHBoxLayout();
    auto *addBtn = new QPushButton(trText("افزودن", "Add"), &dlg);
    addBtn->setFixedHeight(32);
    auto *cancelBtn = new QPushButton(trText("لغو", "Cancel"), &dlg);
    cancelBtn->setFixedHeight(32);
    btns->addWidget(addBtn);
    btns->addWidget(cancelBtn);
    lay->addLayout(btns);
    connect(addBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted)
        return;

    const QString text = edit->toPlainText().trimmed();
    if (text.isEmpty()) {
        QMessageBox::warning(this, trText("کانفیگ تکی", "Single config"),
                             trText("یه لینک URI یا JSON کانفیگ اینجا پیست کن.", "Paste a URI link or a config JSON here."));
        return;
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
            QMessageBox::critical(this, trText("خطا", "Error"), err);
            return;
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
    if (newFlat < m_flatItems.size())
        ui.configTree->setCurrentItem(m_flatItems.at(newFlat));
    saveAllSettings();
    appendLog(trText("کانفیگ تکی اضافه شد.", "Single config added."));
    updateStatus();
}

void MainWindow::onLinksReady(const QStringList &links)
{
    m_addBtn->setEnabled(true);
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
    if (target >= 0 && target < m_flatItems.size())
        ui.configTree->setCurrentItem(m_flatItems.at(target));
    m_suppressConfigRestart = false;
    saveAllSettings();

    if (isUpdate)
        appendLog(trText("اشتراک به‌روزرسانی شد: %1 کانفیگ.", "Subscription updated: %1 configs.").arg(links.size()));
    else
        appendLog(trText("%1 کانفیگ از اشتراک دریافت و ذخیره شد.", "%1 configs received from subscription and saved.").arg(links.size()));

    if (contentChanged && (m_proc->xrayRunning() || m_proc->psiphonRunning()))
        onConfigChanged();
}

void MainWindow::onFetchFailed(const QString &message)
{
    m_addBtn->setEnabled(true);
    m_pendingSubUrl.clear();
    m_pendingUpdateEntry = -1;
    emit errorOccurred(message); // QML error dialog (widget window is hidden)
    appendLog(trText("خطا در دریافت اشتراک: %1", "Subscription fetch failed: %1").arg(message));
}

void MainWindow::onConnectedRegion(const QString &code)
{
    appendLog(trText("✅ اتصال سایفون برقرار شد — ریجن خروجی: %1", "✅ Psiphon connected — egress region: %1")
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

void MainWindow::onConfigChanged()
{
    const int index = selectedFlatIndex();
    m_settings.setSelectedConfigIndex(index);
    refreshConfigLabels();
    if (m_suppressConfigRestart || index < 0)
        return;
    if (!m_proc->xrayRunning() && !m_proc->psiphonRunning())
        return;

    appendLog(trText("تغییر کانفیگ موتور — در حال اعمال کانفیگ جدید...", "Engine config changed — applying new config..."));
    QString binName;
    QStringList args;
    if (!writeCoreConfig(binName, args)) {
        appendLog(trText("اعمال کانفیگ جدید ناموفق بود.", "Failed to apply the new config."));
        return;
    }
    const QString bin = m_proc->findBinary(binName);
    if (bin.isEmpty()) {
        appendLog(trText("باینری موتور (%1) پیدا نشد.", "Engine binary (%1) not found.").arg(binName));
        return;
    }
    m_proc->restartEngine(bin, args);
    appendLog(trText("موتور با کانفیگ جدید راه‌اندازی مجدد شد.", "Engine restarted with the new config."));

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

QString MainWindow::defaultInterfaceName() const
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
        const QRegularExpression re(QStringLiteral("interface:\\s*(\\S+)"));
        const auto m = re.match(QString::fromUtf8(route.readAllStandardOutput()));
        if (m.hasMatch())
            return m.captured(1);
    }
#endif
    return QString();
}

void MainWindow::injectTunBind(QJsonObject &outbound, CoreEngine engine) const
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

bool MainWindow::writeCoreConfig(QString &binaryName, QStringList &args)
{
    const int idx = selectedFlatIndex();
    if (idx < 0 || idx >= m_links.size()) {
        // NOTE: no QMessageBox here — the widget window is hidden, so a
        // dialog parented to it is invisible/frozen-feeling in the QML UI.
        // errorOccurred opens the QML error dialog instead.
        emit errorOccurred(trText("اول از دکمهٔ افزودن یک اشتراک یا کانفیگ تکی اضافه کن.",
                                  "Use the Add button first to add a subscription or a single config."));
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
        emit errorOccurred(trText("نوشتن کانفیگ موتور ممکن نیست", "Cannot write engine config"));
        return false;
    }
    f.write(QJsonDocument(cfg).toJson(QJsonDocument::Indented));

    binaryName = sing ? QStringLiteral("sing-box") : QStringLiteral("xray");
    m_engineName = binaryName;
    args = sing ? QStringList{QStringLiteral("run"), QStringLiteral("-c"), path}
                : QStringList{QStringLiteral("run"), QStringLiteral("-config"), path};
    return true;
}

bool MainWindow::writePsiphonConfigFile(int regionIndex, const QString &path)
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

QString MainWindow::tunDnsServiceName() const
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

QString MainWindow::tunDnsBackupPath() const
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

void MainWindow::restoreTunDnsServers(bool allowElevatedFallback)
{
    QFile bf(tunDnsBackupPath());
    if (!bf.open(QIODevice::ReadOnly))
        return;
    const QString content = QString::fromUtf8(bf.readAll());
    bf.close();
    QFile::remove(tunDnsBackupPath());
    const QString service = tunDnsServiceName();
    QStringList args{QStringLiteral("-setdnsservers"), service};
    for (const QString &line : content.split(QLatin1Char('\n'))) {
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
        appendLog(trText("DNS سیستم بازگردانده شد.", "System DNS restored."));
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
        appendLog(trText("DNS سیستم بازگردانده شد.", "System DNS restored."));
    else
        appendLog(trText("بازگردانی DNS سیستم ناموفق بود.", "Failed to restore system DNS."));
}

bool MainWindow::startTunPreCore()
{
    if (!m_tunMode)
        return true;
    if (m_proc->tunRunning())
        return true;
    const QString bin = m_proc->findBinary(QStringLiteral("sing-box"));
    if (bin.isEmpty()) {
        appendLog(trText("باینری sing-box برای TUN پیدا نشد.", "sing-box binary not found for TUN."));
        return false;
    }
    // Another tunnel/VPN owning the default route (e.g. a second utun from
    // another client) fights our auto_route routes and blackholes traffic.
    // Fail loudly (caller rolls back to system proxy) instead of silently.
    {
        QProcess route;
        route.start(QStringLiteral("/sbin/route"), {QStringLiteral("-n"), QStringLiteral("get"), QStringLiteral("default")});
        if (route.waitForFinished(3000)) {
            const QRegularExpression re(QStringLiteral("interface:\\s*(\\S+)"));
            const auto m = re.match(QString::fromUtf8(route.readAllStandardOutput()));
            if (m.hasMatch()) {
                const QString iface = m.captured(1);
                if (iface.startsWith(QStringLiteral("utun")) && iface != QStringLiteral("utun100")) {
                    appendLog(trText("TUN دیگری فعال است (%1)؛ اول آن را خاموش کن.", "Another TUN/VPN is active (%1); turn it off first.").arg(iface));
                    emit errorOccurred(trText("یک TUN/VPN دیگر (%1) فعال است و با این تونل تداخل دارد؛ اول آن را خاموش کن.",
                                               "Another TUN/VPN (%1) is active and conflicts with this tunnel; turn it off first.").arg(iface));
                    return false;
                }
            }
        }
    }
    if (m_tunEngine == QStringLiteral("tun2proxy")) {
        const QString bin2 = m_proc->findBinary(QStringLiteral("tun2proxy"));
        if (bin2.isEmpty()) {
            appendLog(trText("باینری tun2proxy برای TUN پیدا نشد.", "tun2proxy binary not found for TUN."));
            emit errorOccurred(trText("باینری tun2proxy در پوشه Resources برنامه نیست؛ آن را آنجا بگذار و دوباره بیلد بگیر.",
                                      "The tun2proxy binary is missing from the app Resources folder; place it there and rebuild."));
            return false;
        }
        appendLog(trText("شروع tun2proxy — تأیید مدیر سیستم لازم است...", "Starting tun2proxy — administrator approval required..."));
        QString sudoErr2;
        if (m_proc->ensureTunSudoers(bin2, sudoErr2))
            appendLog(trText("دستیار TUN بدون پسورد آماده است.", "Password-less TUN helper is ready."));
        else
            appendLog(trText("نصب دستیار TUN ناموفق بود (%1)؛ با پرامپت موقت ادامه می‌دهیم.", "TUN helper setup failed (%1); continuing with per-launch prompt.").arg(sudoErr2));
        QString pamErr2;
        if (!m_proc->ensurePamTid(pamErr2))
            appendLog(trText("فعال‌سازی Touch ID برای sudo ناموفق بود (%1).", "Enabling Touch ID for sudo failed (%1).").arg(pamErr2));
        const int port = (m_usePsiphon && m_proc->psiphonRunning()) ? RegionCatalog::kPsiphonSocksPort
                                                                    : RegionCatalog::kXraySocksPort;
        QString err2;
        if (!m_proc->startTun2Proxy(bin2, port, supportDir() + QStringLiteral("/tun-core.log"), err2)) {
            appendLog(trText("شروع tun2proxy ناموفق بود: %1", "tun2proxy failed to start: %1").arg(err2));
            return false;
        }
        QFile pidFile2(supportDir() + QStringLiteral("/tun.pid"));
        if (pidFile2.open(QIODevice::WriteOnly | QIODevice::Truncate))
            pidFile2.write(QByteArray::number(m_proc->tunPid()));
        appendLog(trText("حالت TUN (tun2proxy) روشن شد.", "TUN mode on (tun2proxy)."));
        return true;
    }
    const QString cfgPath = supportDir() + QStringLiteral("/tun-pre-config.json");
    const QJsonObject cfg = SingBoxConfigBuilder::buildTun(RegionCatalog::kXraySocksPort,
                                                           RegionCatalog::kPsiphonSocksPort,
                                                           RegionCatalog::kTunApiPort,
                                                           defaultInterfaceName());
    QFile f(cfgPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        appendLog(trText("نوشتن کانفیگ TUN ممکن نیست.", "Cannot write TUN config."));
        return false;
    }
    f.write(QJsonDocument(cfg).toJson(QJsonDocument::Indented));
    f.close();

    appendLog(trText("شروع هستهٔ TUN — تأیید مدیر سیستم لازم است...", "Starting TUN core — administrator approval required..."));
    // One-time setup (first TUN use only): installs the root-owned sing-box
    // copy + NOPASSWD sudoers rule so later TUN start/stop never prompt.
    // On failure we simply fall back to the per-launch elevated path.
    QString sudoErr;
    if (m_proc->ensureTunSudoers(bin, sudoErr))
        appendLog(trText("دستیار TUN بدون پسورد آماده است.", "Password-less TUN helper is ready."));
    else
        appendLog(trText("نصب دستیار TUN ناموفق بود (%1)؛ با پرامپت موقت ادامه می‌دهیم.", "TUN helper setup failed (%1); continuing with per-launch prompt.").arg(sudoErr));
    QString pamErr;
    if (!m_proc->ensurePamTid(pamErr))
        appendLog(trText("فعال‌سازی Touch ID برای sudo ناموفق بود (%1).", "Enabling Touch ID for sudo failed (%1).").arg(pamErr));
    QString err;
    if (!m_proc->startTun(bin, cfgPath, supportDir() + QStringLiteral("/tun-core.log"), err)) {
        appendLog(trText("شروع TUN ناموفق بود: %1", "TUN failed to start: %1").arg(err));
        return false;
    }
    QFile pidFile(supportDir() + QStringLiteral("/tun.pid"));
    if (pidFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
        pidFile.write(QByteArray::number(m_proc->tunPid()));
    appendLog(trText("حالت TUN روشن شد — کل ترافیک سیستم تونل می‌شود.", "TUN mode on — all system traffic is tunnelled."));
    applyTunSelector();
    return true;
}

void MainWindow::applyTunSelector(bool restartTun2Proxy)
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

void MainWindow::setTunEngine(const QString &engine)
{
    const QString normalized = (engine == QStringLiteral("tun2proxy")) ? engine : QStringLiteral("singbox");
    if (m_tunEngine == normalized || m_tunTransition)
        return;
    const QString old = m_tunEngine;
    m_tunEngine = normalized;
    m_settings.setTunEngine(normalized);
    appendLog(trText("موتور تونل: %1", "Tunnel engine: %1").arg(normalized));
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

void MainWindow::setTunMode(bool on)
{
    if (m_tunMode == on || m_tunTransition)
        return;
    m_tunTransition = true;
    m_tunMode = on;
    m_settings.setTunMode(on);
    if (on) {
        appendLog(trText("حالت TUN روشن شد.", "TUN mode on."));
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
                    emit errorOccurred(trText("باینری موتور (%1) پیدا نشد.", "Engine binary (%1) not found.").arg(binName));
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
                emit errorOccurred(trText("فعال‌سازی TUN ناموفق بود؛ به پروکسی سیستم برگشتیم.",
                                          "Failed to enable TUN; reverted to system proxy."));
            }
        }
    } else {
        appendLog(trText("حالت TUN خاموش شد — بازگشت به پروکسی سیستم.", "TUN mode off — back to system proxy."));
        if (m_proc->tunRunning()) {
            m_proc->stopTun();
            QFile::remove(supportDir() + QStringLiteral("/tun.pid"));
        }
        restoreTunDnsServers(true);
        if (m_proc->xrayRunning() && !m_proxyApplied)
            applyProxy(true);
    }
    m_tunTransition = false;
    updateStatus();
    emit uiStateChanged();
}

void MainWindow::startAll()
{
    if (m_proc->xrayRunning() || m_proc->psiphonRunning()) {
        appendLog(trText("قبلاً شروع شده است.", "Already running."));
        return;
    }
    QString coreBinName;
    QStringList coreArgs;
    if (!writeCoreConfig(coreBinName, coreArgs))
        return;

    const QString coreBin = m_proc->findBinary(coreBinName);
    if (coreBin.isEmpty()) {
        emit errorOccurred(trText("باینری موتور (%1) در پوشهٔ Resources برنامه نیست.",
                                  "The engine (%1) binary is missing from the app Resources folder.").arg(coreBinName));
        return;
    }

    appendLog(trText("شروع موتور (%1) روی پورت %2 ...", "Starting engine (%1) on port %2...")
                  .arg(coreBinName, QString::number(RegionCatalog::kXraySocksPort)));
    if (!m_proc->startEngine(coreBin, coreArgs)) {
        emit errorOccurred(trText("موتور شروع نشد", "Engine failed to start"));
        return;
    }

    if (m_tunMode && !startTunPreCore()) {
        appendLog(trText("بدون TUN اتصال کامل نمی‌شود؛ موتور متوقف شد.", "Connection aborted without TUN; engine stopped."));
        m_proc->stopAll();
        updateStatus();
        return;
    }

    appendLog(trText("موتور وصل شد — حالا ریجن سایفون را از لیست انتخاب کن.", "Engine connected — now pick a Psiphon region from the list."));
    updateStatus();
}

void MainWindow::stopAll()
{
    m_proc->stopAll();
    updateStatus();
}

void MainWindow::applyProxy(bool enable)
{
    QString err;
    const bool ok = enable ? SystemProxy::apply(currentProxyPort(), err) : SystemProxy::remove(err);
    if (ok) {
        m_proxyApplied = enable;
        m_appliedProxyPort = enable ? currentProxyPort() : -1;
        appendLog(enable ? trText("پروکسی سیستم فعال شد (Wi-Fi → 127.0.0.1:%1)", "System proxy on (Wi-Fi → 127.0.0.1:%1)")
                               .arg(currentProxyPort())
                         : trText("پروکسی سیستم حذف شد", "System proxy removed"));
    } else {
        appendLog(trText("خطا در اعمال پروکسی سیستم: %1", "System proxy error: %1").arg(err));
    }
    updateStatus();
}

void MainWindow::toggleConnection()
{
    if (m_tunTransition)
        return; // elevated TUN start/stop in progress (waits pump events)
    m_tunTransition = true;
    if (m_proc->xrayRunning() || m_proc->psiphonRunning()) {
        appendLog(trText("در حال قطع اتصال...", "Disconnecting..."));
        // Disconnecting also turns the TUN switch off (persisted), so the
        // next Connect starts in system-proxy mode instead of silently
        // re-enabling the tunnel.
        if (m_tunMode) {
            m_tunMode = false;
            m_settings.setTunMode(false);
        }
        m_proc->stopAll();
        QFile::remove(supportDir() + QStringLiteral("/tun.pid"));
        restoreTunDnsServers(true);
        m_activePsiphonRegion = -1;
        if (m_proxyApplied)
            applyProxy(false);
        updatePortLabel();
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

QVariantList MainWindow::configRows() const
{
    QVariantList rows;
    int flat = 0;
    for (int e = 0; e < m_entries.size(); ++e) {
        const LibraryEntry &entry = m_entries.at(e);
        if (entry.isSubscription) {
            const QString host = QUrl(entry.url).host();
            const QString title = host.isEmpty()
                ? trText("اشتراک", "Subscription")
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
                m.insert(QStringLiteral("pingTimeout"), suffix.contains(trText("تایم‌اوت", "Timeout")));
                QString col = QStringLiteral("#9ca3af");
                if (suffix.contains(trText("تایم‌اوت", "Timeout"))) {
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
            m.insert(QStringLiteral("pingTimeout"), suffix.contains(trText("تایم‌اوت", "Timeout")));
            QString col = QStringLiteral("#9ca3af");
            if (suffix.contains(trText("تایم‌اوت", "Timeout"))) {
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

QVariantList MainWindow::regionRows() const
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
                     m_regionPingTexts.at(i).contains(trText("تایم‌اوت", "Timeout")));
        m.insert(QStringLiteral("active"), i == m_activePsiphonRegion);
        m.insert(QStringLiteral("selected"), i == cur);
        rows.append(m);
    }
    return rows;
}

void MainWindow::showQmlWindow()
{
    if (m_qmlWindow) {
        m_qmlWindow->show();
        m_qmlWindow->raise();
        m_qmlWindow->requestActivate();
    } else {
        show();
        raise();
        activateWindow();
    }
}

void MainWindow::fetchSubscriptionUrl(const QString &url)
{
    startSubscriptionFetch(url);
}

bool MainWindow::addSingleConfigText(const QString &textIn)
{
    const QString text = textIn.trimmed();
    if (text.isEmpty()) {
        emit errorOccurred(trText("یه لینک URI یا JSON کانفیگ اینجا پیست کن.", "Paste a URI link or a config JSON here."));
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
    if (newFlat < m_flatItems.size())
        ui.configTree->setCurrentItem(m_flatItems.at(newFlat));
    saveAllSettings();
    appendLog(trText("کانفیگ تکی اضافه شد.", "Single config added."));
    updateStatus();
    return true;
}

void MainWindow::selectConfig(int flatIndex)
{
    if (flatIndex >= 0 && flatIndex < m_flatItems.size())
        ui.configTree->setCurrentItem(m_flatItems.at(flatIndex));
}

void MainWindow::pingConfig(int flatIndex)
{
    if (flatIndex < 0 || flatIndex >= m_links.size())
        return;
    m_pingAllActive = false;
    m_pingEndRow = -1;
    startPingForRow(flatIndex);
}

void MainWindow::pingAllConfigs()
{
    pingAll();
}

void MainWindow::deleteConfig(int flatIndex)
{
    deleteConfigAtFlat(flatIndex);
}

void MainWindow::deleteSubscriptionEntry(int entryIndex)
{
    deleteSubscriptionGroup(entryIndex);
}

void MainWindow::toggleGroup(int entryIndex)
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

void MainWindow::updateSubscriptionEntry(int entryIndex)
{
    if (entryIndex < 0 || entryIndex >= m_entries.size() || !m_entries.at(entryIndex).isSubscription)
        return;
    m_pendingUpdateEntry = entryIndex;
    startSubscriptionFetch(m_entries.at(entryIndex).url);
}

void MainWindow::toggleConnect()
{
    toggleConnection();
}

void MainWindow::setUsePsiphon(bool on)
{
    if (ui.psiphonSwitch)
        ui.psiphonSwitch->setChecked(on);
    else
        onPsiphonSwitchChanged(on);
}

void MainWindow::selectRegion(int index)
{
    if (index >= 0 && index < ui.regionList->topLevelItemCount())
        ui.regionList->setCurrentItem(ui.regionList->topLevelItem(index));
}

void MainWindow::pingRegion(int index)
{
    pingRegionRow(index);
}

void MainWindow::setLanguageByCode(const QString &code)
{
    setLanguage(code == QStringLiteral("en") ? AppLanguage::En : AppLanguage::Fa);
}

void MainWindow::quitCompletely()
{
    quitApp();
}
