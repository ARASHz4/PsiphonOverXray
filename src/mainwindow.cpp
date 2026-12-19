#include "mainwindow.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QSystemTrayIcon>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <QHBoxLayout>

namespace {
struct Region {
    const char *code;
    const char *flag;
};
const Region kRegions[] = {
    {"AT", "🇦🇹"},
    {"AU", "🇦🇺"},
    {"BE", "🇧🇪"},
    {"CA", "🇨🇦"},
    {"CH", "🇨🇭"},
    {"CZ", "🇨🇿"},
    {"DE", "🇩🇪"},
    {"DK", "🇩🇰"},
    {"ES", "🇪🇸"},
    {"FI", "🇫🇮"},
    {"FR", "🇫🇷"},
    {"GB", "🇬🇧"},
    {"ID", "🇮🇩"},
    {"IE", "🇮🇪"},
    {"IN", "🇮🇳"},
    {"IT", "🇮🇹"},
    {"JP", "🇯🇵"},
    {"NL", "🇳🇱"},
    {"NO", "🇳🇴"},
    {"PL", "🇵🇱"},
    {"RO", "🇷🇴"},
    {"RS", "🇷🇸"},
    {"SE", "🇸🇪"},
    {"SG", "🇸🇬"},
    {"US", "🇺🇸"},
};
const int kRegionCount = static_cast<int>(sizeof(kRegions) / sizeof(kRegions[0]));

// Replaced with the real key from psiphon01/psiphon.config after writing this file.
const char *kRemoteServerListPublicKey = "MIICIDANBgkqhkiG9w0BAQEFAAOCAg0AMIICCAKCAgEAt7Ls+/39r+T6zNW7GiVpJfzq/xvL9SBH5rIFnk0RXYEYavax3WS6HOD35eTAqn8AniOwiH+DOkvgSKF2caqk/y1dfq47Pdymtwzp9ikpB1C5OfAysXzBiwVJlCdajBKvBZDerV1cMvRzCKvKwRmvDmHgphQQ7WfXIGbRbmmk6opMBh3roE42KcotLFtqp0RRwLtcBRNtCdsrVsjiI1Lqz/lH+T61sGjSjQ3CHMuZYSQJZo/KrvzgQXpkaCTdbObxHqb6/+i1qaVOfEsvjoiyzTxJADvSytVtcTjijhPEV6XskJVHE1Zgl+7rATr/pDQkw6DPCNBS1+Y6fy7GstZALQXwEDN/qhQI9kWkHijT8ns+i1vGg00Mk/6J75arLhqcodWsdeG/M/moWgqQAnlZAGVtJI1OgeF5fsPpXu4kctOfuZlGjVZXQNW34aOzm8r8S0eVZitPlbhcPiR4gT/aSMz/wd8lZlzZYsje/Jr8u/YtlwjjreZrGRmG8KMOzukV3lLmMppXFMvl4bxv6YFEmIuTsOhbLTwFgh7KYNjodLj/LsqRVfwz31PgWQFTEPICV7GCvgVlPRxnofqKSjgTWI4mxDhBpVcATvaoBl1L/6WLbFvBsoAUBItWwctO2xalKxF5szhGm8lccoc5MZr8kfE0uxMgsxz4er68iCID+rsCAQM=";

QString percentDecode(const QString &s)
{
    return QUrl::fromPercentEncoding(s.toUtf8());
}

QMap<QString, QString> queryMap(const QUrlQuery &q)
{
    QMap<QString, QString> m;
    const auto items = q.queryItems(QUrl::FullyDecoded);
    for (const auto &kv : items)
        m.insert(kv.first, kv.second);
    return m;
}

QJsonObject streamSettingsFromParams(const QMap<QString, QString> &p,
                                     const QString &fallbackHost = QString())
{
    QJsonObject stream;
    const QString network = p.value(QStringLiteral("type"), QStringLiteral("tcp"));
    const QString security = p.value(QStringLiteral("security"));
    stream.insert(QStringLiteral("network"), network);
    if (security == QStringLiteral("tls") || security == QStringLiteral("reality"))
        stream.insert(QStringLiteral("security"), security);

    if (security == QStringLiteral("tls")) {
        QJsonObject tls;
        QString sni = p.value(QStringLiteral("sni"));
        if (sni.isEmpty())
            sni = p.value(QStringLiteral("host"));
        if (sni.isEmpty())
            sni = fallbackHost;
        // Some SNIs get reset by DPI (e.g. subscription panel domains).
        // Send the server hostname as SNI instead, but verify the peer
        // certificate against the original SNI name.
        const bool hostIsIp = !QHostAddress(fallbackHost).isNull();
        if (!sni.isEmpty() && !fallbackHost.isEmpty() && !hostIsIp && sni != fallbackHost) {
            tls.insert(QStringLiteral("serverName"), fallbackHost);
            tls.insert(QStringLiteral("verifyPeerCertByName"), sni);
        } else if (!sni.isEmpty()) {
            tls.insert(QStringLiteral("serverName"), sni);
        }
        const QString fp = p.value(QStringLiteral("fp"));
        tls.insert(QStringLiteral("fingerprint"), fp.isEmpty() ? QStringLiteral("chrome") : fp);
        const QString alpn = p.value(QStringLiteral("alpn"));
        if (!alpn.isEmpty()) {
            QJsonArray arr;
            for (const QString &a : alpn.split(QLatin1Char(',')))
                arr.append(a.trimmed());
            tls.insert(QStringLiteral("alpn"), arr);
        }
        // Note: Xray 26 removed tlsSettings.allowInsecure; certificates are verified normally.
        stream.insert(QStringLiteral("tlsSettings"), tls);
    } else if (security == QStringLiteral("reality")) {
        QJsonObject reality;
        const QString sni = p.value(QStringLiteral("sni"));
        if (!sni.isEmpty())
            reality.insert(QStringLiteral("serverName"), sni);
        reality.insert(QStringLiteral("publicKey"), p.value(QStringLiteral("pbk")));
        reality.insert(QStringLiteral("shortId"), p.value(QStringLiteral("sid")));
        const QString spx = p.value(QStringLiteral("spx"));
        if (!spx.isEmpty())
            reality.insert(QStringLiteral("spiderX"), percentDecode(spx));
        const QString fp = p.value(QStringLiteral("fp"));
        reality.insert(QStringLiteral("fingerprint"), fp.isEmpty() ? QStringLiteral("chrome") : fp);
        stream.insert(QStringLiteral("realitySettings"), reality);
    }

    const QString path = p.value(QStringLiteral("path"));
    const QString host = p.value(QStringLiteral("host"));
    if (network == QStringLiteral("ws")) {
        QJsonObject ws;
        ws.insert(QStringLiteral("path"), path.isEmpty() ? QStringLiteral("/") : path);
        if (!host.isEmpty()) {
            QJsonObject headers;
            headers.insert(QStringLiteral("Host"), host);
            ws.insert(QStringLiteral("headers"), headers);
        }
        stream.insert(QStringLiteral("wsSettings"), ws);
    } else if (network == QStringLiteral("grpc") || network == QStringLiteral("gun")) {
        QJsonObject grpc;
        grpc.insert(QStringLiteral("serviceName"), path);
        grpc.insert(QStringLiteral("multiMode"),
                    p.value(QStringLiteral("mode")) == QStringLiteral("multi"));
        stream.insert(QStringLiteral("grpcSettings"), grpc);
    } else if (network == QStringLiteral("httpupgrade")) {
        QJsonObject up;
        up.insert(QStringLiteral("path"), path.isEmpty() ? QStringLiteral("/") : path);
        if (!host.isEmpty())
            up.insert(QStringLiteral("host"), host);
        stream.insert(QStringLiteral("httpupgradeSettings"), up);
    } else if (network == QStringLiteral("splithttp") || network == QStringLiteral("xhttp")) {
        QJsonObject xh;
        xh.insert(QStringLiteral("path"), path.isEmpty() ? QStringLiteral("/") : path);
        if (!host.isEmpty())
            xh.insert(QStringLiteral("host"), host);
        const QString mode = p.value(QStringLiteral("mode"));
        if (!mode.isEmpty())
            xh.insert(QStringLiteral("mode"), mode);
        stream.insert(QStringLiteral("xhttpSettings"), xh);
    } else if (network == QStringLiteral("quic")) {
        QJsonObject quic;
        quic.insert(QStringLiteral("security"), p.value(QStringLiteral("quicSecurity"), QStringLiteral("none")));
        quic.insert(QStringLiteral("key"), path);
        stream.insert(QStringLiteral("quicSettings"), quic);
    } else if (network == QStringLiteral("kcp")) {
        QJsonObject kcp;
        QJsonObject header;
        header.insert(QStringLiteral("type"), p.value(QStringLiteral("headerType"), QStringLiteral("none")));
        kcp.insert(QStringLiteral("header"), header);
        if (!path.isEmpty())
            kcp.insert(QStringLiteral("seed"), path);
        stream.insert(QStringLiteral("kcpSettings"), kcp);
    } else if (network == QStringLiteral("tcp") && p.value(QStringLiteral("headerType")) == QStringLiteral("http")) {
        QJsonObject tcp;
        QJsonObject header;
        header.insert(QStringLiteral("type"), QStringLiteral("http"));
        QJsonObject request;
        request.insert(QStringLiteral("version"), QStringLiteral("1.1"));
        request.insert(QStringLiteral("method"), QStringLiteral("GET"));
        request.insert(QStringLiteral("path"), QJsonArray{path.isEmpty() ? QStringLiteral("/") : path});
        if (!host.isEmpty()) {
            QJsonObject headers;
            headers.insert(QStringLiteral("Host"), QJsonArray{host});
            request.insert(QStringLiteral("headers"), headers);
        }
        header.insert(QStringLiteral("request"), request);
        tcp.insert(QStringLiteral("header"), header);
        stream.insert(QStringLiteral("tcpSettings"), tcp);
    }
    return stream;
}

bool buildOutboundFromLink(const QString &link, QJsonObject &out, QString &err)
{
    const QUrl url(link);
    const QString scheme = url.scheme().toLower();
    const QMap<QString, QString> p = queryMap(QUrlQuery(url.query()));

    if (scheme == QStringLiteral("vless")) {
        QJsonObject user;
        user.insert(QStringLiteral("id"), percentDecode(url.userName()));
        user.insert(QStringLiteral("encryption"), p.value(QStringLiteral("encryption"), QStringLiteral("none")));
        const QString flow = p.value(QStringLiteral("flow"));
        if (!flow.isEmpty())
            user.insert(QStringLiteral("flow"), flow);
        QJsonObject vnext;
        vnext.insert(QStringLiteral("address"), url.host());
        vnext.insert(QStringLiteral("port"), url.port());
        vnext.insert(QStringLiteral("users"), QJsonArray{user});
        QJsonObject settings;
        settings.insert(QStringLiteral("vnext"), QJsonArray{vnext});
        out.insert(QStringLiteral("protocol"), QStringLiteral("vless"));
        out.insert(QStringLiteral("settings"), settings);
        out.insert(QStringLiteral("streamSettings"), streamSettingsFromParams(p, url.host()));
        out.insert(QStringLiteral("tag"), QStringLiteral("proxy"));
        return true;
    }

    if (scheme == QStringLiteral("trojan")) {
        QJsonObject server;
        server.insert(QStringLiteral("address"), url.host());
        server.insert(QStringLiteral("port"), url.port());
        server.insert(QStringLiteral("password"), percentDecode(url.userName()));
        QJsonObject settings;
        settings.insert(QStringLiteral("servers"), QJsonArray{server});
        out.insert(QStringLiteral("protocol"), QStringLiteral("trojan"));
        out.insert(QStringLiteral("settings"), settings);
        out.insert(QStringLiteral("streamSettings"), streamSettingsFromParams(p, url.host()));
        out.insert(QStringLiteral("tag"), QStringLiteral("proxy"));
        return true;
    }

    if (scheme == QStringLiteral("vmess")) {
        const QString b64 = link.mid(QStringLiteral("vmess://").size());
        const QByteArray decoded = QByteArray::fromBase64(b64.toUtf8());
        const QJsonDocument doc = QJsonDocument::fromJson(decoded);
        if (!doc.isObject()) {
            err = QStringLiteral("بدنهٔ VMess قابل خواندن نیست");
            return false;
        }
        const QJsonObject v = doc.object();
        QJsonObject user;
        user.insert(QStringLiteral("id"), v.value(QStringLiteral("id")).toString());
        user.insert(QStringLiteral("alterId"), v.value(QStringLiteral("aid")).toVariant().toInt());
        const QString scy = v.value(QStringLiteral("scy")).toString();
        user.insert(QStringLiteral("security"), scy.isEmpty() ? QStringLiteral("auto") : scy);
        const QString flow = v.value(QStringLiteral("flow")).toString();
        if (!flow.isEmpty())
            user.insert(QStringLiteral("flow"), flow);
        QJsonObject vnext;
        vnext.insert(QStringLiteral("address"), v.value(QStringLiteral("add")).toString());
        vnext.insert(QStringLiteral("port"), v.value(QStringLiteral("port")).toVariant().toInt());
        vnext.insert(QStringLiteral("users"), QJsonArray{user});
        QJsonObject settings;
        settings.insert(QStringLiteral("vnext"), QJsonArray{vnext});
        out.insert(QStringLiteral("protocol"), QStringLiteral("vmess"));
        out.insert(QStringLiteral("settings"), settings);

        QMap<QString, QString> mp;
        mp.insert(QStringLiteral("type"), v.value(QStringLiteral("net")).toString());
        mp.insert(QStringLiteral("security"), v.value(QStringLiteral("tls")).toString());
        mp.insert(QStringLiteral("host"), v.value(QStringLiteral("host")).toString());
        mp.insert(QStringLiteral("path"), v.value(QStringLiteral("path")).toString());
        mp.insert(QStringLiteral("sni"), v.value(QStringLiteral("sni")).toString());
        mp.insert(QStringLiteral("alpn"), v.value(QStringLiteral("alpn")).toString());
        mp.insert(QStringLiteral("fp"), v.value(QStringLiteral("fp")).toString());
        mp.insert(QStringLiteral("headerType"), v.value(QStringLiteral("type")).toString());
        out.insert(QStringLiteral("streamSettings"), streamSettingsFromParams(mp, v.value(QStringLiteral("add")).toString()));
        out.insert(QStringLiteral("tag"), QStringLiteral("proxy"));
        return true;
    }

    if (scheme == QStringLiteral("ss") || scheme == QStringLiteral("shadowsocks")) {
        QString method;
        QString password;
        if (!url.password().isEmpty()) {
            method = percentDecode(url.userName());
            password = percentDecode(url.password());
        } else {
            QString ui = percentDecode(url.userName());
            if (!ui.contains(QLatin1Char(':'))) {
                QByteArray dec = QByteArray::fromBase64(ui.toUtf8(), QByteArray::Base64UrlEncoding);
                if (dec.isEmpty())
                    dec = QByteArray::fromBase64(ui.toUtf8());
                ui = QString::fromUtf8(dec);
            }
            const int idx = ui.indexOf(QLatin1Char(':'));
            if (idx < 0) {
                err = QStringLiteral("یوزرنیم Shadowsocks قابل خواندن نیست");
                return false;
            }
            method = ui.left(idx);
            password = ui.mid(idx + 1);
        }
        QJsonObject server;
        server.insert(QStringLiteral("address"), url.host());
        server.insert(QStringLiteral("port"), url.port());
        server.insert(QStringLiteral("method"), method);
        server.insert(QStringLiteral("password"), password);
        QJsonObject settings;
        settings.insert(QStringLiteral("servers"), QJsonArray{server});
        out.insert(QStringLiteral("protocol"), QStringLiteral("shadowsocks"));
        out.insert(QStringLiteral("settings"), settings);
        out.insert(QStringLiteral("tag"), QStringLiteral("proxy"));
        return true;
    }

    err = QStringLiteral("پروتکل پشتیبانی نمی‌شود: %1").arg(scheme);
    return false;
}
} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      m_net(new QNetworkAccessManager(this)),
      m_xray(new QProcess(this)),
      m_psiphon(new QProcess(this))
{
    setWindowTitle(QStringLiteral("PsiphonOverXray"));
    resize(840, 640);

    auto *central = new QWidget(this);
    setCentralWidget(central);
    auto *layout = new QVBoxLayout(central);

    auto *title = new QLabel(QStringLiteral("PsiphonOverXray — VLESS + Psiphon"), central);
    title->setStyleSheet(QStringLiteral("font-size: 20px; font-weight: bold;"));
    layout->addWidget(title);

    layout->addWidget(new QLabel(QStringLiteral("لینک اشتراک (Subscription URL):"), central));
    auto *subRow = new QHBoxLayout();
    m_subUrlEdit = new QLineEdit(central);
    m_subUrlEdit->setPlaceholderText(QStringLiteral("https://example.com/sub/..."));
    m_fetchBtn = new QPushButton(QStringLiteral("دریافت کانفیگ‌ها"), central);
    subRow->addWidget(m_subUrlEdit, 1);
    subRow->addWidget(m_fetchBtn);
    layout->addLayout(subRow);

    auto *cfgRow = new QHBoxLayout();
    cfgRow->addWidget(new QLabel(QStringLiteral("کانفیگ انتخابی Xray:"), central));
    m_configCombo = new QComboBox(central);
    cfgRow->addWidget(m_configCombo, 1);
    layout->addLayout(cfgRow);

    auto *modeRow = new QHBoxLayout();
    modeRow->addWidget(new QLabel(QStringLiteral("حالت اتصال:"), central));
    m_modeCombo = new QComboBox(central);
    m_modeCombo->addItem(QStringLiteral("از طریق سایفون (VLESS ← Psiphon)"));
    m_modeCombo->addItem(QStringLiteral("مستقیم با Xray (بدون سایفون)"));
    modeRow->addWidget(m_modeCombo, 1);
    layout->addLayout(modeRow);

    auto *row = new QHBoxLayout();
    m_regionLabel = new QLabel(QStringLiteral("ریجن سایفون:"), central);
    row->addWidget(m_regionLabel);
    m_regionCombo = new QComboBox(central);
    for (int i = 0; i < kRegionCount; ++i) {
        m_regionCombo->addItem(QStringLiteral("%1 %2").arg(QString::fromUtf8(kRegions[i].flag), QString::fromLatin1(kRegions[i].code)),
                                 QString::fromLatin1(kRegions[i].code));
    }
    row->addWidget(m_regionCombo);
    m_portLabel = new QLabel(central);
    row->addWidget(m_portLabel);
    layout->addLayout(row);

    auto *btnRow = new QHBoxLayout();
    auto *startBtn = new QPushButton(QStringLiteral("شروع"), central);
    auto *stopBtn = new QPushButton(QStringLiteral("توقف"), central);
    auto *proxyBtn = new QPushButton(QStringLiteral("اعمال پروکسی سیستم (مک)"), central);
    auto *unproxyBtn = new QPushButton(QStringLiteral("حذف پروکسی سیستم"), central);
    btnRow->addWidget(startBtn);
    btnRow->addWidget(stopBtn);
    btnRow->addWidget(proxyBtn);
    btnRow->addWidget(unproxyBtn);
    layout->addLayout(btnRow);

    m_statusLabel = new QLabel(QStringLiteral("وضعیت: متوقف"), central);
    m_statusLabel->setStyleSheet(QStringLiteral("font-weight: bold; padding: 8px; background: #eef2ff; border-radius: 8px;"));
    m_statusLabel->setWordWrap(true);
    layout->addWidget(m_statusLabel);

    m_logEdit = new QPlainTextEdit(central);
    m_logEdit->setReadOnly(true);
    layout->addWidget(m_logEdit, 3);

    for (QProcess *p : {m_xray, m_psiphon}) {
        p->setProcessChannelMode(QProcess::MergedChannels);
        connect(p, &QProcess::readyReadStandardOutput, this, [this, p]() {
            const QString out = QString::fromUtf8(p->readAllStandardOutput()).trimmed();
            appendLog(out);
            if (p == m_psiphon) {
                const QRegularExpression re(QStringLiteral("\"serverRegion\"\\s*:\\s*\"([A-Z]+)\""));
                const auto match = re.match(out);
                if (match.hasMatch())
                    appendLog(QStringLiteral("✅ اتصال سایفون برقرار شد — ریجن خروجی: %1").arg(match.captured(1)));
            }
        });
        connect(p, &QProcess::stateChanged, this, [this](QProcess::ProcessState) { updateStatus(); });
    }

    connect(m_net, &QNetworkAccessManager::finished, this, &MainWindow::onSubscriptionFinished);
    connect(m_fetchBtn, &QPushButton::clicked, this, &MainWindow::fetchSubscription);
    connect(m_subUrlEdit, &QLineEdit::textChanged, this, [](const QString &t) {
        QSettings settings;
        settings.setValue(QStringLiteral("subscriptionUrl"), t);
        settings.sync();
    });
    connect(m_configCombo, &QComboBox::currentIndexChanged, this, [](int idx) {
        QSettings settings;
        settings.setValue(QStringLiteral("selectedConfigIndex"), idx);
        settings.sync();
    });
    connect(m_regionCombo, &QComboBox::currentIndexChanged, this, &MainWindow::onRegionChanged);
    connect(m_modeCombo, &QComboBox::currentIndexChanged, this, &MainWindow::onModeChanged);
    connect(startBtn, &QPushButton::clicked, this, &MainWindow::startAll);
    connect(stopBtn, &QPushButton::clicked, this, &MainWindow::stopAll);
    connect(proxyBtn, &QPushButton::clicked, this, &MainWindow::applySystemProxy);
    connect(unproxyBtn, &QPushButton::clicked, this, &MainWindow::removeSystemProxy);

    m_tray = new QSystemTrayIcon(makeTrayIcon(), this);
    m_tray->setToolTip(QStringLiteral("PsiphonOverXray"));
    auto *trayMenu = new QMenu(this);
    trayMenu->addAction(QStringLiteral("نمایش برنامه"), this, [this]() {
        show();
        raise();
        activateWindow();
    });
    trayMenu->addSeparator();
    trayMenu->addAction(QStringLiteral("خروج کامل"), this, [this]() { quitApp(); });
    m_tray->setContextMenu(trayMenu);
    connect(m_tray, &QSystemTrayIcon::activated, this, &MainWindow::trayActivated);
    m_tray->show();
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() { shutdownCleanly(); });

    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &MainWindow::updateStatus);
    timer->start(1000);

    loadSettings();
    onRegionChanged(m_regionCombo->currentIndex());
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
                            QStringLiteral("برنامه در ترِی در حال اجرا باقی ماند. برای خروج کامل، از منوی ترِی گزینهٔ «خروج کامل» را بزنید."),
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
    stopAll();
    if (m_proxyApplied)
        applyProxy(false);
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

QString MainWindow::findBinary(const QString &name) const
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        appDir + QStringLiteral("/../Resources/") + name,
        appDir + QStringLiteral("/") + name,
        QDir::currentPath() + QStringLiteral("/resources/") + name,
        QStringLiteral("/opt/homebrew/bin/") + name,
        QStringLiteral("/usr/local/bin/") + name,
    };
    for (const QString &c : candidates) {
        QFileInfo fi(c);
        if (fi.exists() && fi.isExecutable())
            return fi.absoluteFilePath();
    }
    return QString();
}

QString MainWindow::supportDir() const
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(dir);
    return dir;
}

int MainWindow::socksPortFor(int regionIndex) const
{
    Q_UNUSED(regionIndex);
    return 1081;
}

int MainWindow::httpPortFor(int regionIndex) const
{
    Q_UNUSED(regionIndex);
    return 8081;
}

void MainWindow::onRegionChanged(int index)
{
    if (index < 0)
        return;
    {
        QSettings settings;
        settings.setValue(QStringLiteral("regionIndex"), index);
        settings.setValue(QStringLiteral("regionCode"), QString::fromLatin1(kRegions[index].code));
        settings.sync();
    }
    if (directMode()) {
        m_portLabel->setText(QStringLiteral("SOCKS مستقیم Xray: 127.0.0.1:%1").arg(m_xraySocksPort));
        return;
    }
    m_portLabel->setText(QStringLiteral("SOCKS سایفون: 127.0.0.1:%1").arg(socksPortFor(index)));

    // Apply region change live: restart Psiphon with the new region config.
    if (m_psiphon->state() == QProcess::Running) {
        const QString code = QString::fromLatin1(kRegions[index].code);
        appendLog(QStringLiteral("تغییر ریجن سایفون به %1 — راه‌اندازی مجدد سایفون...").arg(code));
        m_psiphon->terminate();
        if (!m_psiphon->waitForFinished(3000)) {
            m_psiphon->kill();
            m_psiphon->waitForFinished(3000);
        }
        const QString bin = findBinary(QStringLiteral("psiphon-tunnel-core"));
        if (bin.isEmpty()) {
            appendLog(QStringLiteral("باینری سایفون پیدا نشد."));
            updateStatus();
            return;
        }
        const QString base = supportDir() + QDir::separator() +
                             QStringLiteral("psiphon-") + code.toLower();
        QDir().mkpath(base);
        const QString cfg = base + QStringLiteral("/psiphon.config");
        if (!writePsiphonConfig(index, cfg)) {
            appendLog(QStringLiteral("نوشتن کانفیگ سایفون ناموفق بود."));
            updateStatus();
            return;
        }
        m_psiphon->setWorkingDirectory(base);
        m_psiphon->start(bin, {QStringLiteral("-config"), cfg});
        if (!m_psiphon->waitForStarted(3000))
            appendLog(QStringLiteral("خطا در شروع مجدد سایفون"));
        updateStatus();
    }
}

bool MainWindow::directMode() const
{
    return m_modeCombo && m_modeCombo->currentIndex() == 1;
}

int MainWindow::currentProxyPort() const
{
    return directMode() ? m_xraySocksPort : socksPortFor(m_regionCombo->currentIndex());
}

void MainWindow::onModeChanged(int index)
{
    {
        QSettings settings;
        settings.setValue(QStringLiteral("modeIndex"), index);
        settings.sync();
    }
    const bool direct = directMode();
    if (m_regionLabel)
        m_regionLabel->setVisible(!direct);
    m_regionCombo->setVisible(!direct);
    onRegionChanged(m_regionCombo->currentIndex());
    updateStatus();
}

void MainWindow::appendLog(const QString &text)
{
    if (!text.isEmpty())
        m_logEdit->appendPlainText(text);
}

void MainWindow::updateStatus()
{
    const bool xrayRunning = m_xray->state() == QProcess::Running;
    const bool psiphonRunning = m_psiphon->state() == QProcess::Running;
    const QString code = QString::fromLatin1(kRegions[m_regionCombo->currentIndex()].code);
    const QString proxyState = m_proxyApplied ? QStringLiteral("فعال") : QStringLiteral("غیرفعال");
    if (directMode()) {
        m_statusLabel->setText(
            QStringLiteral("حالت اتصال: مستقیم با Xray | Xray: %1 (SOCKS %2) | پروکسی سیستم: %3")
                .arg(xrayRunning ? QStringLiteral("روشن") : QStringLiteral("خاموش"))
                .arg(m_xraySocksPort)
                .arg(proxyState));
    } else {
        m_statusLabel->setText(
            QStringLiteral("حالت اتصال: از طریق سایفون (%1) | Xray: %2 | سایفون: %3 (SOCKS %4) | پروکسی سیستم: %5")
                .arg(code)
                .arg(xrayRunning ? QStringLiteral("روشن") : QStringLiteral("خاموش"))
                .arg(psiphonRunning ? QStringLiteral("روشن") : QStringLiteral("خاموش"))
                .arg(socksPortFor(m_regionCombo->currentIndex()))
                .arg(proxyState));
    }
}

void MainWindow::loadSettings()
{
    QSettings settings;
    const QString url = settings.value(QStringLiteral("subscriptionUrl")).toString();
    if (!url.isEmpty())
        m_subUrlEdit->setText(url);

    m_links = settings.value(QStringLiteral("configLinks")).toStringList();
    m_configCombo->clear();
    for (const QString &link : m_links)
        m_configCombo->addItem(displayNameForLink(link));

    const int cfgIdx = settings.value(QStringLiteral("selectedConfigIndex"), m_links.isEmpty() ? -1 : 0).toInt();
    if (cfgIdx >= 0 && cfgIdx < m_configCombo->count())
        m_configCombo->setCurrentIndex(cfgIdx);

    const int modeIdx = settings.value(QStringLiteral("modeIndex"), 0).toInt();
    if (modeIdx >= 0 && modeIdx < m_modeCombo->count())
        m_modeCombo->setCurrentIndex(modeIdx);

    const QString regionCode = settings.value(QStringLiteral("regionCode")).toString();
    const int codeIdx = regionCode.isEmpty() ? -1 : m_regionCombo->findData(regionCode);
    if (codeIdx >= 0) {
        m_regionCombo->setCurrentIndex(codeIdx);
    } else {
        const int regionIdx = settings.value(QStringLiteral("regionIndex"), 0).toInt();
        if (regionIdx >= 0 && regionIdx < m_regionCombo->count())
            m_regionCombo->setCurrentIndex(regionIdx);
    }

    if (!m_links.isEmpty())
        appendLog(QStringLiteral("%1 کانفیگ ذخیره‌شده بارگذاری شد.").arg(m_links.size()));
}

void MainWindow::saveSettings()
{
    QSettings settings;
    settings.setValue(QStringLiteral("subscriptionUrl"), m_subUrlEdit->text());
    settings.setValue(QStringLiteral("configLinks"), m_links);
    settings.setValue(QStringLiteral("selectedConfigIndex"), m_configCombo->currentIndex());
    settings.setValue(QStringLiteral("regionIndex"), m_regionCombo->currentIndex());
    settings.setValue(QStringLiteral("regionCode"), QString::fromLatin1(kRegions[m_regionCombo->currentIndex()].code));
    settings.setValue(QStringLiteral("modeIndex"), m_modeCombo->currentIndex());
    settings.sync();
}

QString MainWindow::displayNameForLink(const QString &link) const
{
    const QUrl u(link);
    QString remark = percentDecode(u.fragment());
    if (!remark.isEmpty())
        return remark;
    return QStringLiteral("%1://%2:%3").arg(u.scheme(), u.host(), QString::number(u.port()));
}

void MainWindow::fetchSubscription()
{
    const QString text = m_subUrlEdit->text().trimmed();
    const QUrl url(text);
    if (!url.isValid() || url.scheme().isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("لینک نامعتبر"),
                             QStringLiteral("لطفاً یک لینک اشتراک معتبر وارد کنید."));
        return;
    }
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", "v2rayNG/1.2.0");
    request.setRawHeader("Accept", "*/*");
    auto *reply = m_net->get(request);
    connect(reply, &QNetworkReply::sslErrors, this, [reply](const QList<QSslError> &errs) {
        reply->ignoreSslErrors(errs);
    });
    m_fetchBtn->setEnabled(false);
    appendLog(QStringLiteral("در حال دریافت اشتراک از سرور..."));
}

void MainWindow::onSubscriptionFinished(QNetworkReply *reply)
{
    m_fetchBtn->setEnabled(true);
    if (reply->error() != QNetworkReply::NoError) {
        QMessageBox::critical(this, QStringLiteral("خطا"),
                              QStringLiteral("دریافت اشتراک ناموفق بود: %1").arg(reply->errorString()));
        reply->deleteLater();
        return;
    }

    QString content = QString::fromUtf8(reply->readAll()).trimmed();
    reply->deleteLater();

    if (!content.contains(QStringLiteral("://")))
        content = QString::fromUtf8(QByteArray::fromBase64(content.toUtf8()));

    if (content.startsWith(QStringLiteral("proxies:"))) {
        QMessageBox::warning(this, QStringLiteral("فرمت Clash"),
                             QStringLiteral("این اشتراک خروجی Clash (YAML) است و پشتیبانی نمی‌شود. خروجی Base64 لینک‌های VLESS لازم است."));
        return;
    }

    m_links.clear();
    m_configCombo->clear();
    const QStringList lines = content.split(QRegularExpression(QStringLiteral("[\\r\\n]+")), Qt::SkipEmptyParts);
    for (const QString &rawLine : lines) {
        const QString line = rawLine.trimmed();
        const int sep = line.indexOf(QStringLiteral("://"));
        if (sep < 0)
            continue;
        const QString scheme = line.left(sep).toLower();
        if (scheme != QStringLiteral("vless") && scheme != QStringLiteral("vmess") &&
            scheme != QStringLiteral("trojan") && scheme != QStringLiteral("ss") &&
            scheme != QStringLiteral("shadowsocks"))
            continue;
        const QString remark = displayNameForLink(line);
        m_links.append(line);
        m_configCombo->addItem(remark);
    }

    if (m_links.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("خالی"),
                             QStringLiteral("هیچ کانفیگ VLESS/VMess/Trojan/Shadowsocks توی اشتراک پیدا نشد."));
        return;
    }
    saveSettings();
    appendLog(QStringLiteral("%1 کانفیگ از اشتراک دریافت شد.").arg(m_links.size()));
}

bool MainWindow::writeXrayConfig()
{
    const int idx = m_configCombo->currentIndex();
    if (idx < 0 || idx >= m_links.size()) {
        QMessageBox::warning(this, QStringLiteral("انتخاب کانفیگ"),
                             QStringLiteral("اول لینک اشتراک را وارد کن و یک کانفیگ از لیست انتخاب کن."));
        return false;
    }

    QJsonObject outbound;
    QString err;
    if (!buildOutboundFromLink(m_links.at(idx), outbound, err)) {
        QMessageBox::critical(this, QStringLiteral("خطا"), err);
        return false;
    }

    m_xraySocksPort = 18080;
    QJsonObject socks;
    socks.insert(QStringLiteral("listen"), QStringLiteral("127.0.0.1"));
    socks.insert(QStringLiteral("port"), m_xraySocksPort);
    socks.insert(QStringLiteral("protocol"), QStringLiteral("socks"));
    QJsonObject socksSettings;
    socksSettings.insert(QStringLiteral("auth"), QStringLiteral("noauth"));
    socksSettings.insert(QStringLiteral("udp"), true);
    socks.insert(QStringLiteral("settings"), socksSettings);
    socks.insert(QStringLiteral("tag"), QStringLiteral("socks"));

    QJsonObject direct;
    direct.insert(QStringLiteral("tag"), QStringLiteral("direct"));
    direct.insert(QStringLiteral("protocol"), QStringLiteral("freedom"));

    QJsonObject cfg;
    QJsonObject log;
    log.insert(QStringLiteral("loglevel"), QStringLiteral("warning"));
    cfg.insert(QStringLiteral("log"), log);
    cfg.insert(QStringLiteral("inbounds"), QJsonArray{socks});
    cfg.insert(QStringLiteral("outbounds"), QJsonArray{outbound, direct});

    const QString path = supportDir() + QStringLiteral("/xray-config.json");
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::critical(this, QStringLiteral("خطا"), QStringLiteral("نوشتن کانفیگ Xray ممکن نیست"));
        return false;
    }
    f.write(QJsonDocument(cfg).toJson(QJsonDocument::Indented));
    return true;
}

bool MainWindow::writePsiphonConfig(int regionIndex, const QString &path)
{
    const QString dirName = QStringLiteral("psiphon-") +
                            QString::fromLatin1(kRegions[regionIndex].code).toLower();
    const QString base = supportDir() + QDir::separator() + dirName;
    const QString dataDir = base + QStringLiteral("/data");
    QDir().mkpath(dataDir);

    QJsonObject cfg;
    cfg.insert(QStringLiteral("LocalSocksProxyPort"), socksPortFor(regionIndex));
    cfg.insert(QStringLiteral("LocalHttpProxyPort"), httpPortFor(regionIndex));
    cfg.insert(QStringLiteral("EgressRegion"), QString::fromLatin1(kRegions[regionIndex].code));
    cfg.insert(QStringLiteral("PropagationChannelId"), QStringLiteral("FFFFFFFFFFFFFFFF"));
    cfg.insert(QStringLiteral("SponsorId"), QStringLiteral("FFFFFFFFFFFFFFFF"));
    cfg.insert(QStringLiteral("RemoteServerListDownloadFilename"), QStringLiteral("remote_server_list"));
    cfg.insert(QStringLiteral("RemoteServerListUrl"),
               QStringLiteral("https://s3.amazonaws.com//psiphon/web/mjr4-p23r-puwl/server_list_compressed"));
    cfg.insert(QStringLiteral("RemoteServerListSignaturePublicKey"),
               QString::fromLatin1(kRemoteServerListPublicKey));
    cfg.insert(QStringLiteral("UseIndistinguishableTLS"), true);
    cfg.insert(QStringLiteral("DataRootDirectory"), dataDir);
    cfg.insert(QStringLiteral("UpstreamProxyURL"),
               QStringLiteral("socks5://127.0.0.1:%1").arg(m_xraySocksPort));

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    f.write(QJsonDocument(cfg).toJson(QJsonDocument::Indented));
    return true;
}

void MainWindow::startAll()
{
    if (m_xray->state() == QProcess::Running || m_psiphon->state() == QProcess::Running) {
        appendLog(QStringLiteral("قبلاً شروع شده است."));
        return;
    }
    if (!writeXrayConfig())
        return;

    const bool direct = directMode();
    const QString xrayBin = findBinary(QStringLiteral("xray"));
    const QString psiphonBin = findBinary(QStringLiteral("psiphon-tunnel-core"));
    if (xrayBin.isEmpty() || (!direct && psiphonBin.isEmpty())) {
        QMessageBox::warning(this, QStringLiteral("باینری پیدا نشد"),
                             QStringLiteral("باینری‌های xray / psiphon-tunnel-core در پوشهٔ Resources برنامه نیستند."));
        return;
    }

    const int idx = m_regionCombo->currentIndex();
    const QString base = supportDir() + QDir::separator() + QStringLiteral("psiphon-") +
                         QString::fromLatin1(kRegions[idx].code).toLower();
    QDir().mkpath(base);
    const QString psiphonCfg = base + QStringLiteral("/psiphon.config");
    if (!direct && !writePsiphonConfig(idx, psiphonCfg)) {
        QMessageBox::critical(this, QStringLiteral("خطا"), QStringLiteral("نوشتن کانفیگ سایفون ممکن نیست"));
        return;
    }

    appendLog(QStringLiteral("شروع Xray روی پورت %1 ...").arg(m_xraySocksPort));
    m_xray->start(xrayBin, {QStringLiteral("run"), QStringLiteral("-config"),
                            supportDir() + QStringLiteral("/xray-config.json")});
    if (!m_xray->waitForStarted(3000)) {
        QMessageBox::critical(this, QStringLiteral("خطا"), QStringLiteral("Xray شروع نشد"));
        return;
    }

    if (direct) {
        appendLog(QStringLiteral("حالت مستقیم: فقط Xray روی SOCKS %1 — سایفون اجرا نمی‌شود.").arg(m_xraySocksPort));
        updateStatus();
        return;
    }

    appendLog(QStringLiteral("شروع سایفون %1 روی پورت SOCKS %2 ...")
                  .arg(QString::fromLatin1(kRegions[idx].code), QString::number(socksPortFor(idx))));
    m_psiphon->setWorkingDirectory(base);
    m_psiphon->start(psiphonBin, {QStringLiteral("-config"), psiphonCfg});
    if (!m_psiphon->waitForStarted(3000)) {
        QMessageBox::critical(this, QStringLiteral("خطا"), QStringLiteral("سایفون شروع نشد"));
        return;
    }
    updateStatus();
}

void MainWindow::stopAll()
{
    for (QProcess *p : {m_psiphon, m_xray}) {
        if (p->state() != QProcess::NotRunning) {
            p->terminate();
            if (!p->waitForFinished(3000))
                p->kill();
        }
    }
    updateStatus();
}

void MainWindow::applyProxy(bool enable)
{
#if defined(Q_OS_MACOS)
    const QString service = QStringLiteral("Wi-Fi");
    QString shell;
    if (enable) {
        shell = QStringLiteral("/usr/sbin/networksetup -setsocksfirewallproxy \"%1\" 127.0.0.1 %2 && "
                               "/usr/sbin/networksetup -setsocksfirewallproxystate \"%1\" on")
                    .arg(service, QString::number(currentProxyPort()));
    } else {
        shell = QStringLiteral("/usr/sbin/networksetup -setsocksfirewallproxystate \"%1\" off").arg(service);
    }

    const QString script =
        QStringLiteral("do shell script \"%1\" with administrator privileges")
            .arg(shell.replace(QLatin1Char('"'), QStringLiteral("\\\"")));

    QProcess proc;
    proc.start(QStringLiteral("/usr/bin/osascript"), {QStringLiteral("-e"), script});
    if (proc.waitForFinished(120000)) {
        m_proxyApplied = enable;
        appendLog(enable ? QStringLiteral("پروکسی سیستم فعال شد (Wi-Fi → 127.0.0.1:%1)")
                            .arg(currentProxyPort())
                         : QStringLiteral("پروکسی سیستم حذف شد"));
    } else {
        appendLog(QStringLiteral("خطا در اعمال پروکسی سیستم: %1")
                      .arg(QString::fromUtf8(proc.readAllStandardError())));
    }
#else
    Q_UNUSED(enable);
    appendLog(QStringLiteral("اعمال پروکسی سیستم فقط روی macOS فعال است."));
#endif
}

void MainWindow::applySystemProxy()
{
    applyProxy(true);
}

void MainWindow::removeSystemProxy()
{
    applyProxy(false);
}
