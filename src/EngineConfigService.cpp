#include "EngineConfigService.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QHostAddress>
#include <QHostInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QThread>
#include <QTimer>
#include <QUrl>

#include "LibraryManager.h"
#include "LinkConverter.h"
#include "PingManager.h"
#include "ProcessManager.h"
#include "RegionCatalog.h"
#include "SingBoxConfigBuilder.h"
#include "TrafficMonitor.h"
#include "TunManager.h"
#include "XrayConfigBuilder.h"

namespace {
// Chunked wait with event pumping for the config-validation probe: a
// plain waitForFinished froze the window on every Connect/config switch.
bool waitWithEvents(QProcess &proc, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        if (proc.waitForFinished(100))
            return true;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    }
    return proc.state() == QProcess::NotRunning;
}

void sleepWithEvents(int ms)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QThread::msleep(10);
    }
}
} // namespace

namespace {
// In tun2proxy mode, bind the direct/freedom outbound to the physical
// interface too: engine DNS queries (forced 1.1.1.1) egress via that
// outbound and must bypass the tun2proxy fake-IP DNS entirely instead of
// re-entering the tunnel and looping through the engine itself.
void bindDirectOutbound(QJsonObject &cfg, bool sing, const QString &iface)
{
    if (iface.isEmpty())
        return;
    QJsonArray outbounds = cfg.value(QStringLiteral("outbounds")).toArray();
    for (int i = 0; i < outbounds.size(); ++i) {
        QJsonObject ob = outbounds.at(i).toObject();
        const bool isDirect = sing
            ? ob.value(QStringLiteral("type")).toString() == QStringLiteral("direct")
            : ob.value(QStringLiteral("protocol")).toString() == QStringLiteral("freedom");
        if (!isDirect)
            continue;
        if (sing) {
            ob.insert(QStringLiteral("bind_interface"), iface);
        } else {
            QJsonObject ss = ob.value(QStringLiteral("streamSettings")).toObject();
            QJsonObject sockopt = ss.value(QStringLiteral("sockopt")).toObject();
            sockopt.insert(QStringLiteral("interface"), iface);
            ss.insert(QStringLiteral("sockopt"), sockopt);
            ob.insert(QStringLiteral("streamSettings"), ss);
        }
        outbounds[i] = ob;
    }
    cfg.insert(QStringLiteral("outbounds"), outbounds);
}
} // namespace

EngineConfigService::EngineConfigService(LibraryManager *library, ProcessManager *proc, TunManager *tun,
                                         const QString &supportDir, QObject *parent)
    : QObject(parent), m_library(library), m_proc(proc), m_tun(tun), m_supportDir(supportDir)
{
}

QString EngineConfigService::trText(const char *en) const
{
    return QCoreApplication::translate("AppController", en);
}

namespace {
bool isFakePoolIpv4(const QString &data)
{
    const QStringList parts = data.split(QLatin1Char('.'));
    return parts.size() == 4 && parts.at(0) == QStringLiteral("198")
           && (parts.at(1) == QStringLiteral("18") || parts.at(1) == QStringLiteral("19"));
}
bool isUsableIpv4(const QString &data)
{
    QHostAddress addr(data);
    return !addr.isNull() && addr.protocol() == QAbstractSocket::IPv4Protocol && !isFakePoolIpv4(data);
}
} // namespace

QString EngineConfigService::resolveHostToIpv4(const QString &host)
{
    const auto cached = m_resolvedHosts.constFind(host);
    if (cached != m_resolvedHosts.constEnd())
        return cached.value();

    // 1) System resolver first: at config-build time it is healthy in every
    // app flow (no tunnel yet, sing-box hijack active, or plain router DNS)
    // — except when tun2proxy is already active, where it hands out fake
    // pool IPs that isUsableIpv4 rejects.
    {
        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);
        timer.setInterval(6000);
        QString ip;
        const int id = QHostInfo::lookupHost(host, this, [&loop, &ip](const QHostInfo &info) {
            for (const QHostAddress &addr : info.addresses()) {
                if (addr.protocol() == QAbstractSocket::IPv4Protocol && isUsableIpv4(addr.toString())) {
                    ip = addr.toString();
                    break;
                }
            }
            loop.quit();
        });
        Q_UNUSED(id);
        connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
        timer.start();
        loop.exec();
        if (!ip.isEmpty()) {
            emit logLine(trText("Pinned server %1 -> %2").arg(host, ip));
            m_resolvedHosts.insert(host, ip);
            return ip;
        }
    }

    // 2) Direct DoH fallback (system resolver poisoned by an active
    // tun2proxy). JSON DoH needs an explicit Accept header (1.1.1.1 returns
    // an empty/wire-format body without it); Google's endpoint is the second
    // fallback. Both are IP-literal HTTPS, so they need no resolution.
    const QStringList endpoints{
        QStringLiteral("https://1.1.1.1/dns-query?name=%1&type=A"),
        QStringLiteral("https://8.8.8.8/resolve?name=%1&type=A")};
    QNetworkAccessManager nam(this);
    nam.setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
    QString ip;
    for (const QString &endpoint : endpoints) {
        QNetworkRequest req(QUrl(endpoint.arg(QString::fromUtf8(QUrl::toPercentEncoding(host)))));
        req.setRawHeader("Accept", "application/dns-json");
        req.setTransferTimeout(5000);
        QNetworkReply *reply = nam.get(req);
        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);
        timer.setInterval(6000);
        connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
        timer.start();
        loop.exec();

        if (reply->error() == QNetworkReply::NoError) {
            const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            const QJsonArray answers = doc.object().value(QStringLiteral("Answer")).toArray();
            for (const QJsonValue &v : std::as_const(answers)) {
                const QString data = v.toObject().value(QStringLiteral("data")).toString();
                if (isUsableIpv4(data)) {
                    ip = data;
                    break;
                }
            }
        }
        reply->deleteLater();
        if (!ip.isEmpty())
            break;
    }
    if (!ip.isEmpty()) {
        emit logLine(trText("Pinned server %1 -> %2").arg(host, ip));
        m_resolvedHosts.insert(host, ip);
    } else {
        emit logLine(trText("Server pinning failed for %1; keeping hostname").arg(host));
    }
    return ip;
}

void EngineConfigService::pinOutboundServerAddress(QJsonObject &outbound, bool sing)
{
    // Locate the server host field for this outbound shape and pin it to a
    // resolved IPv4 literal when it is a domain name.
    QString host;
    QJsonObject settings = outbound.value(QStringLiteral("settings")).toObject();
    if (sing) {
        host = outbound.value(QStringLiteral("server")).toString();
        if (!host.isEmpty() && QHostAddress(host).protocol() != QAbstractSocket::IPv4Protocol) {
            const QString ip = resolveHostToIpv4(host);
            if (!ip.isEmpty())
                outbound.insert(QStringLiteral("server"), ip);
        }
        return;
    }
    if (!settings.value(QStringLiteral("address")).toString().isEmpty()) {
        host = settings.value(QStringLiteral("address")).toString();
        if (QHostAddress(host).protocol() == QAbstractSocket::IPv4Protocol)
            return;
        const QString ip = resolveHostToIpv4(host);
        if (!ip.isEmpty()) {
            settings.insert(QStringLiteral("address"), ip);
            outbound.insert(QStringLiteral("settings"), settings);
        }
        return;
    }
    for (const QString &key : {QStringLiteral("vnext"), QStringLiteral("servers")}) {
        QJsonArray entries = settings.value(key).toArray();
        if (entries.isEmpty())
            continue;
        QJsonObject first = entries.first().toObject();
        host = first.value(QStringLiteral("address")).toString();
        if (host.isEmpty() || QHostAddress(host).protocol() == QAbstractSocket::IPv4Protocol)
            return;
        const QString ip = resolveHostToIpv4(host);
        if (!ip.isEmpty()) {
            first.insert(QStringLiteral("address"), ip);
            entries[0] = first;
            settings.insert(key, entries);
            outbound.insert(QStringLiteral("settings"), settings);
        }
        return;
    }
}

bool EngineConfigService::writeCoreConfig(QString &binaryName, QStringList &args, bool validate)
{
    const int idx = m_library->selectedFlat();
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
    pinOutboundServerAddress(outbound, engine == CoreEngine::SingBox);

    const bool sing = engine == CoreEngine::SingBox;
    const QString path = m_supportDir + (sing ? QStringLiteral("/singbox-config.json")
                                             : QStringLiteral("/xray-config.json"));
    // In tun2proxy TUN mode the engine must resolve its server hostname via
    // a real resolver, not the tun2proxy-controlled system DNS (which hands
    // out fake 198.18.x.x IPs the engine would then try to dial).
    const bool fakeDnsTunMode = m_tun->mode() && (m_tun->engine() == QStringLiteral("tun2proxy") || m_tun->engine() == QStringLiteral("xray"));
    QJsonObject cfg = sing ? SingBoxConfigBuilder::build(outbound, RegionCatalog::kXraySocksPort, fakeDnsTunMode)
                           : XrayConfigBuilder::build(outbound, RegionCatalog::kXraySocksPort, true, fakeDnsTunMode);
    if (fakeDnsTunMode)
        bindDirectOutbound(cfg, sing, m_tun->defaultInterfaceName());
    // Write atomically (temp file + rename) and close BEFORE anything
    // reads the config: QFile buffers writes until close, so probing or
    // launching the engine while the writer is still open (or another
    // instance truncates the same path) makes the reader see an empty
    // file and fail with EOF.
    const QString tmpPath = path + QStringLiteral(".tmp");
    {
        QFile f(tmpPath);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            emit errorOccurred(trText("Cannot write engine config"));
            return false;
        }
        f.write(QJsonDocument(cfg).toJson(QJsonDocument::Indented));
    }
    if (!QFile::rename(tmpPath, path)) {
        QFile::remove(path);
        if (!QFile::rename(tmpPath, path)) {
            emit errorOccurred(trText("Cannot write engine config"));
            return false;
        }
    }

    binaryName = sing ? QStringLiteral("sing-box") : QStringLiteral("xray");
    // Pre-flight validation with the engine binary itself: without this a
    // bad config (e.g. a format the bundled engine version rejects) only
    // surfaces as the process dying right after start, visible solely in
    // the Log page. Surface the engine's own error in the error dialog.
    if (validate) {
        const QString bin = m_proc->findBinary(binaryName);
        if (!bin.isEmpty()) {
            const QStringList testArgs = sing
                ? QStringList{QStringLiteral("check"), QStringLiteral("-c"), path}
                : QStringList{QStringLiteral("run"), QStringLiteral("-test"), QStringLiteral("-config"), path};
            QString errText;
            int exitCode = -1;
            bool validated = false;
            // One retry on a transient EOF (another instance rewriting the
            // same support-dir file at the same moment).
            for (int attempt = 0; attempt < 2 && !validated; ++attempt) {
                QProcess probe;
                probe.start(bin, testArgs);
                const bool started = probe.waitForStarted(3000);
                const bool finished = started && waitWithEvents(probe, 10000);
                errText = QString::fromUtf8(probe.readAllStandardError()).trimmed();
                if (errText.isEmpty())
                    errText = QString::fromUtf8(probe.readAllStandardOutput()).trimmed();
                exitCode = finished ? probe.exitCode() : -1;
                validated = finished && exitCode == 0;
                if (!validated && attempt == 0 && errText.contains(QStringLiteral("EOF")))
                    sleepWithEvents(200);
            }
            if (!validated) {
                const QStringList errLines = errText.split(QLatin1Char('\n'));
                const QString tail = errLines.mid(qMax(0, errLines.size() - 6)).join(QLatin1Char('\n'));
                emit errorOccurred(trText("Engine config check failed (%1):\n%2")
                                       .arg(binaryName, tail.isEmpty() ? QStringLiteral("exit code %1").arg(exitCode) : tail));
                return false;
            }
        }
    }
    emit engineNameResolved(binaryName);
    if (m_traffic)
        m_traffic->setEngineNameHint(binaryName);
    args = sing ? QStringList{QStringLiteral("run"), QStringLiteral("-c"), path}
                : QStringList{QStringLiteral("run"), QStringLiteral("-config"), path};
    return true;
}

bool EngineConfigService::buildPingEngineConfig(int row, int port, QString &binaryPath, QStringList &args)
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
        emit logLine(trText("Ping %1: %2").arg(row + 1).arg(err));
        return false;
    }
    if (m_tun->mode())
        m_tun->injectBind(outbound, engine);
    pinOutboundServerAddress(outbound, engine == CoreEngine::SingBox);
    const bool sing = engine == CoreEngine::SingBox;
    // Per-port config file: parallel ping jobs must not overwrite each
    // other's config while its engine is starting.
    const bool fakeDnsTunMode = m_tun->mode() && (m_tun->engine() == QStringLiteral("tun2proxy") || m_tun->engine() == QStringLiteral("xray"));
    QJsonObject cfg = sing ? SingBoxConfigBuilder::build(outbound, port, fakeDnsTunMode)
                           : XrayConfigBuilder::build(outbound, port, false, fakeDnsTunMode);
    if (fakeDnsTunMode)
        bindDirectOutbound(cfg, sing, m_tun->defaultInterfaceName());
    const QString cfgPath = m_supportDir + QStringLiteral("/ping-%1-%2-config.json")
                                           .arg(port)
                                           .arg(sing ? QStringLiteral("singbox") : QStringLiteral("xray"));
    {
        QFile f(cfgPath);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return false;
        f.write(QJsonDocument(cfg).toJson(QJsonDocument::Indented));
    }
    const QString binName = sing ? QStringLiteral("sing-box") : QStringLiteral("xray");
    const QString bin = m_proc->findBinary(binName);
    if (bin.isEmpty()) {
        emit logLine(trText("Ping test engine binary (%1) not found.").arg(binName));
        return false;
    }
    binaryPath = bin;
    args = sing ? QStringList{QStringLiteral("run"), QStringLiteral("-c"), cfgPath}
                : QStringList{QStringLiteral("run"), QStringLiteral("-config"), cfgPath};
    return true;
}
