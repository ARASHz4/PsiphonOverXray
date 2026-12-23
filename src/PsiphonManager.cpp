#include "PsiphonManager.h"

#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>

#include "ProcessManager.h"
#include "PsiphonConfigBuilder.h"
#include "RegionCatalog.h"

namespace {
const int kRegionPingTimeoutMs = 10000;
QColor pingColorForMs(qint64 ms)
{
    return ms < 300 ? QColor(22, 163, 74) : (ms < 1000 ? QColor(217, 119, 6) : QColor(220, 38, 38));
}
} // namespace

PsiphonManager::PsiphonManager(ProcessManager *proc, const QString &supportDir, QObject *parent)
    : QObject(parent), m_proc(proc), m_supportDir(supportDir)
{
    m_regionPingTexts.assign(RegionCatalog::count(), QString());
    m_regionPingColors.assign(RegionCatalog::count(), QStringLiteral("#9ca3af"));

    m_net = new QNetworkAccessManager(this);
    m_net->setProxy(QNetworkProxy(QNetworkProxy::Socks5Proxy, QStringLiteral("127.0.0.1"),
                                  RegionCatalog::kPsiphonSocksPort));
    connect(m_net, &QNetworkAccessManager::finished, this, &PsiphonManager::onRegionPingFinished);
}

PsiphonManager::~PsiphonManager() = default;

QString PsiphonManager::trText(const char *en) const
{
    return QCoreApplication::translate("AppController", en);
}

QString PsiphonManager::regionDir(int regionIndex) const
{
    return m_supportDir + QDir::separator() + QStringLiteral("psiphon-") +
           RegionCatalog::codeAt(regionIndex).toLower();
}

QString PsiphonManager::activeRegionCode() const
{
    if (m_activeRegion >= 0)
        return RegionCatalog::codeAt(m_activeRegion);
    // While connecting, the target region is the selected row.
    return (m_connecting && m_regionRow >= 0) ? RegionCatalog::codeAt(m_regionRow) : QString();
}

void PsiphonManager::applyTunSelector(bool restartTun2Proxy)
{
    if (m_tunSelectorFn)
        m_tunSelectorFn(restartTun2Proxy);
}

void PsiphonManager::onRegionChanged(int index)
{
    if (index < 0)
        return;
    emit regionPersistRequested(index);
    if (m_proc->xrayRunning() && (!m_proc->psiphonRunning() || index != m_activeRegion))
        startForRegion(index);
}

void PsiphonManager::selectRegion(int index)
{
    // Deliberately allowed while a previous tunnel is still connecting:
    // startForRegion's restart is async (latest pending request wins in
    // ProcessManager), so switching country mid-handshake just retargets
    // the tunnel. Rapid clicking therefore cannot wedge the process.
    if (index >= 0 && index < RegionCatalog::count()) {
        m_regionRow = index;
        onRegionChanged(index);
    }
}

bool PsiphonManager::startForRegion(int index)
{
    if (index < 0 || index >= RegionCatalog::count())
        return false;
    const QString bin = m_proc->findBinary(QStringLiteral("psiphon-tunnel-core"));
    if (bin.isEmpty()) {
        emit logLine(trText("Psiphon binary not found."));
        return false;
    }
    const QString base = regionDir(index);
    QDir().mkpath(base);
    const QString cfg = base + QStringLiteral("/psiphon.config");
    if (!writeConfigFile(index, cfg)) {
        emit logLine(trText("Failed to write Psiphon config."));
        return false;
    }
    emit logLine(trText("Starting Psiphon %1 on SOCKS port %2...")
                     .arg(RegionCatalog::codeAt(index), QString::number(RegionCatalog::kPsiphonSocksPort)));
    m_proc->restartPsiphon(bin, cfg, base);
    if (m_proc->psiphonRunning()) {
        m_activeRegion = index;
        m_wantPsiphon = true;
        m_connecting = true; // until the ConnectedServerRegion notice (or timeout)
        applyTunSelector(true); // TUN traffic now exits via Psiphon
        QTimer::singleShot(20000, this, [this, index]() {
            if (m_activeRegion == index && m_connecting) {
                m_connecting = false;
                emit stateChanged();
            }
            if (m_usePsiphon && m_proc->psiphonRunning() && m_activeRegion == index &&
                !m_regionPingInProgress && m_autoPingedRegion != index) {
                m_autoPingedRegion = index;
                pingRegionRow(index);
            }
        });
    }
    if (m_proxyAppliedFn && m_proxyAppliedFn() && m_appliedProxyPortFn
        && m_appliedProxyPortFn() != RegionCatalog::kPsiphonSocksPort)
        emit proxyRefreshRequested();
    emit stateChanged();
    return m_proc->psiphonRunning();
}

bool PsiphonManager::writeConfigFile(int regionIndex, const QString &path)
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

void PsiphonManager::pingRegionRow(int row)
{
    if (row < 0 || row >= RegionCatalog::count())
        return;
    if (!m_proc->xrayRunning()) {
        emit logLine(trText("Connect Xray first."));
        return;
    }
    if (m_regionPingInProgress) {
        emit logLine(trText("Ping test already in progress."));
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
    emit stateChanged();
    m_regionPingRestore = m_proc->psiphonRunning() ? m_activeRegion : -1;
    emit logLine(trText("Testing country %1 ...").arg(RegionCatalog::codeAt(row)));

    m_regionRow = row;
    bool justStarted = false;
    if (row != m_activeRegion || !m_proc->psiphonRunning()) {
        justStarted = true;
        if (!startForRegion(row)) {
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

void PsiphonManager::onRegionPingFinished(QNetworkReply *reply)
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
        emit stateChanged();
        emit logLine(trText("Ping country %1: %2").arg(RegionCatalog::codeAt(row), result));
    }
    m_regionPingInProgress = false;
    if (!ok && row == m_autoPingedRegion)
        m_autoPingedRegion = -1;
    const int restore = m_regionPingRestore;
    m_regionPingTarget = -1;
    m_regionPingRestore = -1;
    if (restore >= 0 && restore != row && m_proc->psiphonRunning()) {
        m_regionRow = restore;
        startForRegion(restore);
    }
    emit stateChanged();
}

void PsiphonManager::setUsePsiphon(bool on)
{
    m_usePsiphon = on;
    m_wantPsiphon = on;
    if (on) {
        emit logLine(trText("Psiphon on — pick a country."));
        if (m_proc->xrayRunning())
            startForRegion(m_regionRow);
    } else {
        m_connecting = false;
        m_proc->stopPsiphon();
        m_activeRegion = -1;
        m_autoPingedRegion = -1;
        applyTunSelector(true); // TUN traffic back to the engine directly
        if (m_proxyAppliedFn && m_proxyAppliedFn())
            emit proxyRefreshRequested();
        emit logLine(trText("Psiphon off — direct engine output."));
    }
    emit stateChanged();
}

void PsiphonManager::onConnectedRegion(const QString &code)
{
    emit logLine(trText("✅ Psiphon connected — egress country: %1").arg(code));
    if (m_connecting) {
        m_connecting = false;
        emit stateChanged();
    }
    // Self-heal the displayed active country from the tunnel's own notice
    // (restarts via other paths may have left it unset after the brief
    // psiphon-stop window reset it in syncProcessState()).
    const int codeIdx = RegionCatalog::indexOfCode(code);
    if (codeIdx >= 0 && m_activeRegion != codeIdx) {
        m_activeRegion = codeIdx;
        emit stateChanged();
    }
    if (!m_usePsiphon || m_regionPingInProgress)
        return;
    const int active = m_activeRegion;
    if (active < 0 || active == m_autoPingedRegion)
        return;
    if (RegionCatalog::codeAt(active) != code)
        return;
    m_autoPingedRegion = active;
    pingRegionRow(active);
}

void PsiphonManager::syncProcessState()
{
    if (m_proc->psiphonRunning())
        m_wantPsiphon = m_usePsiphon;
    if (!m_proc->psiphonRunning())
        m_activeRegion = -1;
}

void PsiphonManager::resetSessionState()
{
    m_connecting = false;
    m_activeRegion = -1;
}
