#include "mainwindow.h"

#include <QAction>
#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QActionGroup>
#include <QGuiApplication>
#include <QMenu>
#include <QMenuBar>
#include <QPalette>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QHBoxLayout>

#include "LinkConverter.h"
#include "ProcessManager.h"
#include "PsiphonConfigBuilder.h"
#include "RegionCatalog.h"
#include "SubscriptionManager.h"
#include "SystemProxy.h"
#include "XrayConfigBuilder.h"

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      m_subMgr(new SubscriptionManager(this)),
      m_proc(new ProcessManager(this))
{
    // Load persisted state first so initial texts use the saved language.
    const AppSettingsData saved = m_settings.load();
    m_lang = languageFromString(saved.language);
    applyLanguage();

    setWindowTitle(QStringLiteral("PsiphonOverXray"));
    resize(840, 640);

    auto *central = new QWidget(this);
    setCentralWidget(central);
    auto *layout = new QVBoxLayout(central);

    auto *titleRow = new QHBoxLayout();
    m_titleLabel = new QLabel(central);
    m_titleLabel->setStyleSheet(QStringLiteral("font-size: 20px; font-weight: bold;"));
    titleRow->addWidget(m_titleLabel);
    m_versionLabel = new QLabel(QStringLiteral("v0.2.0"), central);
    m_versionLabel->setStyleSheet(QStringLiteral("color: gray; font-size: 12px;"));
    titleRow->addWidget(m_versionLabel);
    titleRow->addStretch(1);
    m_langLabel = new QLabel(central);
    titleRow->addWidget(m_langLabel);
    m_langCombo = new QComboBox(central);
    m_langCombo->addItem(QStringLiteral("فارسی"));
    m_langCombo->addItem(QStringLiteral("English"));
    titleRow->addWidget(m_langCombo);
    layout->addLayout(titleRow);

    m_subLabel = new QLabel(central);
    layout->addWidget(m_subLabel);
    auto *subRow = new QHBoxLayout();
    m_subUrlEdit = new QLineEdit(central);
    m_subUrlEdit->setPlaceholderText(QStringLiteral("https://example.com/sub/..."));
    m_fetchBtn = new QPushButton(central);
    subRow->addWidget(m_subUrlEdit, 1);
    subRow->addWidget(m_fetchBtn);
    layout->addLayout(subRow);

    auto *cfgRow = new QHBoxLayout();
    m_configLabel = new QLabel(central);
    cfgRow->addWidget(m_configLabel);
    m_configCombo = new QComboBox(central);
    cfgRow->addWidget(m_configCombo, 1);
    layout->addLayout(cfgRow);

    auto *modeRow = new QHBoxLayout();
    m_modeLabel = new QLabel(central);
    modeRow->addWidget(m_modeLabel);
    m_modeCombo = new QComboBox(central);
    modeRow->addWidget(m_modeCombo, 1);
    layout->addLayout(modeRow);

    auto *row = new QHBoxLayout();
    m_regionLabel = new QLabel(central);
    row->addWidget(m_regionLabel);
    m_regionCombo = new QComboBox(central);
    for (int i = 0; i < RegionCatalog::count(); ++i) {
        m_regionCombo->addItem(QStringLiteral("%1 %2").arg(RegionCatalog::flagAt(i), RegionCatalog::codeAt(i)),
                               RegionCatalog::codeAt(i));
    }
    row->addWidget(m_regionCombo);
    m_portLabel = new QLabel(central);
    row->addWidget(m_portLabel);
    layout->addLayout(row);

    auto *btnRow = new QHBoxLayout();
    m_startBtn = new QPushButton(central);
    m_stopBtn = new QPushButton(central);
    m_proxyBtn = new QPushButton(central);
    m_unproxyBtn = new QPushButton(central);
    btnRow->addWidget(m_startBtn);
    btnRow->addWidget(m_stopBtn);
    btnRow->addWidget(m_proxyBtn);
    btnRow->addWidget(m_unproxyBtn);
    layout->addLayout(btnRow);

    m_statusLabel = new QLabel(central);
    m_statusLabel->setStyleSheet(QStringLiteral("font-weight: bold; padding: 8px; background: #eef2ff; border-radius: 8px;"));
    m_statusLabel->setWordWrap(true);
    layout->addWidget(m_statusLabel);

    m_logEdit = new QPlainTextEdit(central);
    m_logEdit->setReadOnly(true);
    layout->addWidget(m_logEdit, 3);

    connect(m_subMgr, &SubscriptionManager::linksReady, this, &MainWindow::onLinksReady);
    connect(m_subMgr, &SubscriptionManager::fetchFailed, this, &MainWindow::onFetchFailed);
    connect(m_proc, &ProcessManager::output, this, &MainWindow::appendLog);
    connect(m_proc, &ProcessManager::stateChanged, this, [this]() { updateStatus(); });
    connect(m_proc, &ProcessManager::connectedRegion, this, &MainWindow::onConnectedRegion);

    connect(m_fetchBtn, &QPushButton::clicked, this, &MainWindow::fetchSubscription);
    connect(m_subUrlEdit, &QLineEdit::textChanged, this,
            [this](const QString &t) { m_settings.setSubscriptionUrl(t); });
    connect(m_configCombo, &QComboBox::currentIndexChanged, this,
            [this](int idx) { m_settings.setSelectedConfigIndex(idx); });
    connect(m_regionCombo, &QComboBox::currentIndexChanged, this, &MainWindow::onRegionChanged);
    connect(m_modeCombo, &QComboBox::currentIndexChanged, this, &MainWindow::onModeChanged);
    connect(m_langCombo, &QComboBox::currentIndexChanged, this, &MainWindow::onLanguageChanged);
    connect(m_startBtn, &QPushButton::clicked, this, &MainWindow::startAll);
    connect(m_stopBtn, &QPushButton::clicked, this, &MainWindow::stopAll);
    connect(m_proxyBtn, &QPushButton::clicked, this, &MainWindow::applySystemProxy);
    connect(m_unproxyBtn, &QPushButton::clicked, this, &MainWindow::removeSystemProxy);

    // Tray (menu-bar) icon
    auto *menuBar = this->menuBar();
    m_settingsMenu = menuBar->addMenu(QString());
    m_langMenu = m_settingsMenu->addMenu(QString());
    m_langFaAction = m_langMenu->addAction(QStringLiteral("فارسی"));
    m_langEnAction = m_langMenu->addAction(QStringLiteral("English"));
    m_langFaAction->setCheckable(true);
    m_langEnAction->setCheckable(true);
    auto *langGroup = new QActionGroup(this);
    langGroup->addAction(m_langFaAction);
    langGroup->addAction(m_langEnAction);
    langGroup->setExclusive(true);
    connect(m_langFaAction, &QAction::triggered, this, [this]() { m_langCombo->setCurrentIndex(0); });
    connect(m_langEnAction, &QAction::triggered, this, [this]() { m_langCombo->setCurrentIndex(1); });
    m_settingsMenu->addSeparator();
    m_aboutAction = m_settingsMenu->addAction(QString(), this, [this]() { showAbout(); });

    m_tray = new QSystemTrayIcon(makeTrayIcon(), this);
    m_tray->setToolTip(QStringLiteral("PsiphonOverXray v0.2.0"));
    auto *trayMenu = new QMenu(this);
    m_showAction = trayMenu->addAction(QString(), this, [this]() {
        show();
        raise();
        activateWindow();
    });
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

    // Apply persisted state
    if (!saved.subscriptionUrl.isEmpty())
        m_subUrlEdit->setText(saved.subscriptionUrl);
    m_links = saved.configLinks;
    m_configCombo->clear();
    for (const QString &link : m_links)
        m_configCombo->addItem(displayNameForLink(link));
    if (saved.selectedConfigIndex >= 0 && saved.selectedConfigIndex < m_configCombo->count())
        m_configCombo->setCurrentIndex(saved.selectedConfigIndex);
    if (saved.modeIndex >= 0 && saved.modeIndex < m_modeCombo->count())
        m_modeCombo->setCurrentIndex(saved.modeIndex);
    const int codeIdx = saved.regionCode.isEmpty() ? -1 : m_regionCombo->findData(saved.regionCode);
    if (codeIdx >= 0)
        m_regionCombo->setCurrentIndex(codeIdx);
    else if (saved.regionIndex >= 0 && saved.regionIndex < m_regionCombo->count())
        m_regionCombo->setCurrentIndex(saved.regionIndex);
    m_langCombo->setCurrentIndex(m_lang == AppLanguage::En ? 1 : 0);

    retranslateUi();
    onModeChanged(m_modeCombo->currentIndex());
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
    if (reason == QSystemTrayIcon::DoubleClick || reason == QSystemTrayIcon::Trigger) {
        show();
        raise();
        activateWindow();
    }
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

bool MainWindow::directMode() const
{
    return m_modeCombo && m_modeCombo->currentIndex() == 1;
}

int MainWindow::currentProxyPort() const
{
    return directMode() ? RegionCatalog::kXraySocksPort : RegionCatalog::kPsiphonSocksPort;
}

QString MainWindow::displayNameForLink(const QString &link)
{
    const QUrl u(link);
    const QString remark = LinkConverter::percentDecode(u.fragment());
    if (!remark.isEmpty())
        return remark;
    return QStringLiteral("%1://%2:%3").arg(u.scheme(), u.host(), QString::number(u.port()));
}

void MainWindow::saveAllSettings()
{
    AppSettingsData d;
    d.subscriptionUrl = m_subUrlEdit->text();
    d.configLinks = m_links;
    d.selectedConfigIndex = m_configCombo->currentIndex();
    d.regionIndex = m_regionCombo->currentIndex();
    d.regionCode = RegionCatalog::codeAt(m_regionCombo->currentIndex());
    d.modeIndex = m_modeCombo->currentIndex();
    d.language = languageToString(m_lang);
    m_settings.save(d);
}

void MainWindow::retranslateUi()
{
    setWindowTitle(QStringLiteral("PsiphonOverXray"));
    m_titleLabel->setText(trText("PsiphonOverXray — اتصال از طریق سایفون روی Xray",
                                 "PsiphonOverXray — Psiphon over Xray"));
    m_subLabel->setText(trText("لینک اشتراک (Subscription URL):", "Subscription URL:"));
    m_fetchBtn->setText(trText("دریافت کانفیگ‌ها", "Fetch configs"));
    m_configLabel->setText(trText("کانفیگ انتخابی Xray:", "Selected Xray config:"));
    m_modeLabel->setText(trText("حالت اتصال:", "Connection mode:"));
    m_modeCombo->setItemText(0, trText("از طریق سایفون (VLESS ← Psiphon)", "Via Psiphon (VLESS ← Psiphon)"));
    m_modeCombo->setItemText(1, trText("مستقیم با Xray (بدون سایفون)", "Direct Xray (no Psiphon)"));
    m_langLabel->setText(trText("زبان:", "Language:"));
    m_regionLabel->setText(trText("ریجن سایفون:", "Psiphon region:"));
    m_startBtn->setText(trText("شروع", "Start"));
    m_stopBtn->setText(trText("توقف", "Stop"));
    m_proxyBtn->setText(trText("اعمال پروکسی سیستم (مک)", "Apply system proxy"));
    m_unproxyBtn->setText(trText("حذف پروکسی سیستم", "Remove system proxy"));
    if (m_showAction)
        m_showAction->setText(trText("نمایش برنامه", "Show window"));
    if (m_quitAction)
        m_quitAction->setText(trText("خروج کامل", "Quit completely"));
    if (m_settingsMenu)
        m_settingsMenu->setTitle(trText("تنظیمات", "Settings"));
    if (m_langMenu)
        m_langMenu->setTitle(trText("زبان", "Language"));
    if (m_aboutAction)
        m_aboutAction->setText(trText("درباره اپلیکیشن", "About"));
    if (m_langFaAction)
        m_langFaAction->setChecked(m_lang == AppLanguage::Fa);
    if (m_langEnAction)
        m_langEnAction->setChecked(m_lang == AppLanguage::En);
    onRegionChanged(m_regionCombo->currentIndex());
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
            if (m_logEdit)
                appendLog(QStringLiteral("Warning: psiphonoverxray_fa.qm not loaded; using English source strings."));
        }
    }
}

void MainWindow::onLanguageChanged(int index)
{
    m_lang = index == 1 ? AppLanguage::En : AppLanguage::Fa;
    m_settings.setLanguage(languageToString(m_lang));
    applyLanguage();
    retranslateUi();
    updateStatus();
}

void MainWindow::onRegionChanged(int index)
{
    if (index < 0)
        return;
    m_settings.setRegion(index, RegionCatalog::codeAt(index));
    if (directMode()) {
        m_portLabel->setText(trText("SOCKS مستقیم Xray: 127.0.0.1:%1", "Direct Xray SOCKS: 127.0.0.1:%1")
                                 .arg(RegionCatalog::kXraySocksPort));
        return;
    }
    m_portLabel->setText(trText("SOCKS سایفون: 127.0.0.1:%1", "Psiphon SOCKS: 127.0.0.1:%1")
                             .arg(RegionCatalog::kPsiphonSocksPort));

    // Apply region change live: restart Psiphon with the new region config.
    if (m_proc->psiphonRunning()) {
        const QString code = RegionCatalog::codeAt(index);
        appendLog(trText("تغییر ریجن سایفون به %1 — راه‌اندازی مجدد سایفون...", "Switching Psiphon region to %1 — restarting Psiphon...")
                      .arg(code));
        const QString bin = m_proc->findBinary(QStringLiteral("psiphon-tunnel-core"));
        if (bin.isEmpty()) {
            appendLog(trText("باینری سایفون پیدا نشد.", "Psiphon binary not found."));
            updateStatus();
            return;
        }
        const QString base = regionDir(index);
        QDir().mkpath(base);
        const QString cfg = base + QStringLiteral("/psiphon.config");
        if (!writePsiphonConfigFile(index, cfg)) {
            appendLog(trText("نوشتن کانفیگ سایفون ناموفق بود.", "Failed to write Psiphon config."));
            updateStatus();
            return;
        }
        m_proc->restartPsiphon(bin, cfg, base);
        updateStatus();
    }
}

void MainWindow::onModeChanged(int index)
{
    m_settings.setModeIndex(index);
    const bool direct = directMode();
    if (m_regionLabel)
        m_regionLabel->setVisible(!direct);
    m_regionCombo->setVisible(!direct);
    onRegionChanged(m_regionCombo->currentIndex());
    updateStatus();
}

void MainWindow::updateStatusStyle()
{
    const QColor bg = palette().color(QPalette::Window);
    const bool dark = bg.lightness() < 128;
    m_statusLabel->setStyleSheet(
        dark ? QStringLiteral("font-weight: bold; padding: 8px; background: #1f2937; color: #e5e7eb; border: 1px solid #374151; border-radius: 8px;")
             : QStringLiteral("font-weight: bold; padding: 8px; background: #eef2ff; color: #111827; border: 1px solid #c7d2fe; border-radius: 8px;"));
}

void MainWindow::showAbout()
{
    QMessageBox::about(
        this, trText("درباره PsiphonOverXray", "About PsiphonOverXray"),
        trText("PsiphonOverXray\nنسخه 0.2.0\n\nسایفون روی Xray (VLESS) — ساخته‌شده با Qt، هستهٔ Xray و هستهٔ تونل Psiphon.",
               "PsiphonOverXray\nVersion 0.2.0\n\nPsiphon over Xray (VLESS) — built with Qt, Xray-core and Psiphon tunnel core."));
}

void MainWindow::updateStatus()
{
    const bool xrayRunning = m_proc->xrayRunning();
    const bool psiphonRunning = m_proc->psiphonRunning();
    const QString code = RegionCatalog::codeAt(m_regionCombo->currentIndex());
    const QString proxyState = m_proxyApplied ? trText("فعال", "active") : trText("غیرفعال", "off");
    const QString on = trText("روشن", "on");
    const QString off = trText("خاموش", "off");
    if (directMode()) {
        m_statusLabel->setText(
            trText("حالت اتصال: مستقیم با Xray | Xray: %1 (SOCKS %2) | پروکسی سیستم: %3",
                   "Connection mode: Direct Xray | Xray: %1 (SOCKS %2) | System proxy: %3")
                .arg(xrayRunning ? on : off)
                .arg(RegionCatalog::kXraySocksPort)
                .arg(proxyState));
    } else {
        m_statusLabel->setText(
            trText("حالت اتصال: از طریق سایفون (%1) | Xray: %2 | سایفون: %3 (SOCKS %4) | پروکسی سیستم: %5",
                   "Connection mode: Via Psiphon (%1) | Xray: %2 | Psiphon: %3 (SOCKS %4) | System proxy: %5")
                .arg(code)
                .arg(xrayRunning ? on : off)
                .arg(psiphonRunning ? on : off)
                .arg(RegionCatalog::kPsiphonSocksPort)
                .arg(proxyState));
    }
}

void MainWindow::appendLog(const QString &text)
{
    if (!text.isEmpty())
        m_logEdit->appendPlainText(text);
}

void MainWindow::fetchSubscription()
{
    const QString text = m_subUrlEdit->text().trimmed();
    const QUrl url(text);
    if (!url.isValid() || url.scheme().isEmpty()) {
        QMessageBox::warning(this, trText("لینک نامعتبر", "Invalid link"),
                             trText("لطفاً یک لینک اشتراک معتبر وارد کنید.", "Please enter a valid subscription URL."));
        return;
    }
    m_settings.setSubscriptionUrl(text);
    m_fetchBtn->setEnabled(false);
    appendLog(trText("در حال دریافت اشتراک از سرور...", "Fetching subscription from server..."));
    m_subMgr->fetch(url);
}

void MainWindow::onLinksReady(const QStringList &links)
{
    m_fetchBtn->setEnabled(true);
    m_links = links;
    m_configCombo->clear();
    for (const QString &link : m_links)
        m_configCombo->addItem(displayNameForLink(link));
    if (!m_links.isEmpty())
        m_configCombo->setCurrentIndex(0);
    saveAllSettings();
    appendLog(trText("%1 کانفیگ از اشتراک دریافت و ذخیره شد.", "%1 configs received from subscription and saved.").arg(m_links.size()));
}

void MainWindow::onFetchFailed(const QString &message)
{
    m_fetchBtn->setEnabled(true);
    QMessageBox::critical(this, trText("خطا", "Error"), message);
    appendLog(trText("خطا در دریافت اشتراک: %1", "Subscription fetch failed: %1").arg(message));
}

void MainWindow::onConnectedRegion(const QString &code)
{
    appendLog(trText("✅ اتصال سایفون برقرار شد — ریجن خروجی: %1", "✅ Psiphon connected — egress region: %1")
                  .arg(code));
}

bool MainWindow::writeXrayConfig()
{
    const int idx = m_configCombo->currentIndex();
    if (idx < 0 || idx >= m_links.size()) {
        QMessageBox::warning(this, trText("انتخاب کانفیگ", "Select a config"),
                             trText("اول لینک اشتراک را وارد کن و یک کانفیگ از لیست انتخاب کن.",
                                    "Enter a subscription URL first and pick a config from the list."));
        return false;
    }

    QJsonObject outbound;
    QString err;
    if (!LinkConverter::buildOutbound(m_links.at(idx), outbound, err)) {
        QMessageBox::critical(this, trText("خطا", "Error"), err);
        return false;
    }

    const QJsonObject cfg = XrayConfigBuilder::build(outbound, RegionCatalog::kXraySocksPort);
    const QString path = supportDir() + QStringLiteral("/xray-config.json");
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::critical(this, trText("خطا", "Error"),
                              trText("نوشتن کانفیگ Xray ممکن نیست", "Cannot write Xray config"));
        return false;
    }
    f.write(QJsonDocument(cfg).toJson(QJsonDocument::Indented));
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

void MainWindow::startAll()
{
    if (m_proc->xrayRunning() || m_proc->psiphonRunning()) {
        appendLog(trText("قبلاً شروع شده است.", "Already running."));
        return;
    }
    if (!writeXrayConfig())
        return;

    const bool direct = directMode();
    const QString xrayBin = m_proc->findBinary(QStringLiteral("xray"));
    const QString psiphonBin = m_proc->findBinary(QStringLiteral("psiphon-tunnel-core"));
    if (xrayBin.isEmpty() || (!direct && psiphonBin.isEmpty())) {
        QMessageBox::warning(this, trText("باینری پیدا نشد", "Binary not found"),
                             trText("باینری‌های xray / psiphon-tunnel-core در پوشهٔ Resources برنامه نیستند.",
                                    "xray / psiphon-tunnel-core binaries are missing from the app Resources folder."));
        return;
    }

    const int idx = m_regionCombo->currentIndex();
    const QString base = regionDir(idx);
    QDir().mkpath(base);
    const QString psiphonCfg = base + QStringLiteral("/psiphon.config");
    if (!direct && !writePsiphonConfigFile(idx, psiphonCfg)) {
        QMessageBox::critical(this, trText("خطا", "Error"),
                              trText("نوشتن کانفیگ سایفون ممکن نیست", "Cannot write Psiphon config"));
        return;
    }

    appendLog(trText("شروع Xray روی پورت %1 ...", "Starting Xray on port %1...").arg(RegionCatalog::kXraySocksPort));
    if (!m_proc->startXray(xrayBin, supportDir() + QStringLiteral("/xray-config.json"))) {
        QMessageBox::critical(this, trText("خطا", "Error"), trText("Xray شروع نشد", "Xray failed to start"));
        return;
    }

    if (direct) {
        appendLog(trText("حالت مستقیم: فقط Xray روی SOCKS %1 — سایفون اجرا نمی‌شود.",
                         "Direct mode: Xray only on SOCKS %1 — Psiphon not started.")
                      .arg(RegionCatalog::kXraySocksPort));
        updateStatus();
        return;
    }

    appendLog(trText("شروع سایفون %1 روی پورت SOCKS %2 ...", "Starting Psiphon %1 on SOCKS port %2...")
                  .arg(RegionCatalog::codeAt(idx), QString::number(RegionCatalog::kPsiphonSocksPort)));
    if (!m_proc->startPsiphon(psiphonBin, psiphonCfg, base)) {
        QMessageBox::critical(this, trText("خطا", "Error"), trText("سایفون شروع نشد", "Psiphon failed to start"));
        return;
    }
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
        appendLog(enable ? trText("پروکسی سیستم فعال شد (Wi-Fi → 127.0.0.1:%1)", "System proxy on (Wi-Fi → 127.0.0.1:%1)")
                               .arg(currentProxyPort())
                         : trText("پروکسی سیستم حذف شد", "System proxy removed"));
    } else {
        appendLog(trText("خطا در اعمال پروکسی سیستم: %1", "System proxy error: %1").arg(err));
    }
    updateStatus();
}

void MainWindow::applySystemProxy()
{
    applyProxy(true);
}

void MainWindow::removeSystemProxy()
{
    applyProxy(false);
}
