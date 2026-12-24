#include "TrafficMonitor.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QProcess>
#include <QTimer>

#include "ProcessManager.h"
#include "RegionCatalog.h"

TrafficMonitor::TrafficMonitor(ProcessManager *proc, QObject *parent)
    : QObject(parent), m_proc(proc)
{
    m_trafficProc = new QProcess(this);
    prepareHiddenConsoleProcess(m_trafficProc);
    m_trafficProc->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_trafficProc, &QProcess::finished, this, [this](int, QProcess::ExitStatus) { parseTrafficSample(); });
    m_timer = new QTimer(this);
    m_timer->setInterval(2500);
    connect(m_timer, &QTimer::timeout, this, [this]() { sampleTraffic(); });
}

void TrafficMonitor::beginSession()
{
    m_active = true;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    m_lastSampleMs = now;
    m_downTotal = 0;
    m_upTotal = 0;
    m_downRate = 0.0;
    m_upRate = 0.0;
    m_lastProcBytes.clear();
    m_lastXrayDown = 0;
    m_lastXrayUp = 0;
    m_samplePrimed = false;
    m_timer->start();
    sampleTraffic();
    emit trafficChanged();
}

void TrafficMonitor::endSession()
{
    m_active = false;
    m_timer->stop();
    emit trafficChanged();
}

void TrafficMonitor::sampleTraffic()
{
    if (!m_active || !m_trafficProc || m_trafficProc->state() == QProcess::Running)
        return;
    // Prefer the Xray StatsService counters (exact inbound traffic). The
    // engine binary is authoritative (m_engineName can be empty when the
    // TUN pre-core was adopted from a previous session); when that query
    // yields no counters we fall back to nettop in parseTrafficSample().
    const bool useXray = !m_proc || m_proc->engineIsXray() || m_engineName == QStringLiteral("xray")
                         || m_engineName.isEmpty();
    if (useXray && m_proc) {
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

void TrafficMonitor::startNettopSample()
{
    m_sampleFromXray = false;
    m_samplePids.clear();
    if (!m_proc)
        return;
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

bool TrafficMonitor::parseXrayStats(const QByteArray &json, quint64 &lastDown, quint64 &lastUp,
                                    quint64 &deltaIn, quint64 &deltaOut)
{
    deltaIn = 0;
    deltaOut = 0;
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    bool found = false;
    for (const QJsonValue &v : doc.object().value(QStringLiteral("stat")).toArray()) {
        const QJsonObject o = v.toObject();
        const QString name = o.value(QStringLiteral("name")).toString();
        const quint64 cur = static_cast<quint64>(o.value(QStringLiteral("value")).toDouble());
        if (name == QStringLiteral("inbound>>>socks>>>traffic>>>downlink")) {
            deltaIn = cur >= lastDown ? cur - lastDown : cur;
            lastDown = cur;
            found = true;
        } else if (name == QStringLiteral("inbound>>>socks>>>traffic>>>uplink")) {
            deltaOut = cur >= lastUp ? cur - lastUp : cur;
            lastUp = cur;
            found = true;
        }
    }
    return found;
}

void TrafficMonitor::parseNettopSample(const QString &text, const QSet<qint64> &pids,
                                       QHash<qint64, QPair<quint64, quint64>> &lastProcBytes,
                                       quint64 &deltaIn, quint64 &deltaOut)
{
    deltaIn = 0;
    deltaOut = 0;
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const QStringList tok = line.simplified().split(QLatin1Char(' '));
        if (tok.size() < 4 || tok.at(0) == QStringLiteral("time"))
            continue;
        const int dot = tok.at(1).lastIndexOf(QLatin1Char('.'));
        if (dot < 0)
            continue;
        bool pidOk = false;
        const qint64 pid = tok.at(1).mid(dot + 1).toLongLong(&pidOk);
        if (!pidOk || !pids.contains(pid))
            continue;
        bool inOk = false;
        bool outOk = false;
        const quint64 curIn = tok.at(2).toULongLong(&inOk);
        const quint64 curOut = tok.at(3).toULongLong(&outOk);
        if (!inOk || !outOk)
            continue;
        const auto last = lastProcBytes.value(pid, {0, 0});
        deltaIn += curIn >= last.first ? curIn - last.first : curIn;
        deltaOut += curOut >= last.second ? curOut - last.second : curOut;
        lastProcBytes[pid] = {curIn, curOut};
    }
}

void TrafficMonitor::parseTrafficSample()
{
    if (!m_active || m_trafficProc->exitStatus() != QProcess::NormalExit)
        return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const double dt = static_cast<double>(now - m_lastSampleMs) / 1000.0;
    quint64 deltaIn = 0;
    quint64 deltaOut = 0;
    if (m_sampleFromXray) {
        if (!parseXrayStats(m_trafficProc->readAllStandardOutput(), m_lastXrayDown, m_lastXrayUp,
                            deltaIn, deltaOut)) {
            // No StatsService on that port (sing-box engine or not yet up):
            // fall back to nettop for this tick instead of staying at zero.
            startNettopSample();
            return;
        }
    } else {
        parseNettopSample(QString::fromUtf8(m_trafficProc->readAllStandardOutput()), m_samplePids,
                          m_lastProcBytes, deltaIn, deltaOut);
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
}
