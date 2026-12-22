#pragma once

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QPair>
#include <QSet>
#include <QString>

class ProcessManager;
class QProcess;
class QTimer;

// Live session traffic stats for the hero card: delta-accumulated byte
// counters sampled every 2.5s while a connection session is active.
// Prefers the Xray StatsService counters (exact inbound traffic) and
// falls back to per-process `nettop` counters (sing-box engine).
// Extracted from AppController; the JSON / nettop line parsing is exposed
// as static helpers so it can be unit-tested without spawning processes.
class TrafficMonitor : public QObject {
    Q_OBJECT

public:
    explicit TrafficMonitor(ProcessManager *proc, QObject *parent = nullptr);

    bool active() const { return m_active; }
    quint64 downloadTotal() const { return m_downTotal; }
    quint64 uploadTotal() const { return m_upTotal; }
    double downloadRate() const { return m_downRate; }
    double uploadRate() const { return m_upRate; }

    // Hint recorded when AppController writes the engine config. The
    // engine binary reported by ProcessManager is authoritative; the
    // hint only covers the empty-name (adopted TUN) case.
    void setEngineNameHint(const QString &name) { m_engineName = name; }

    void beginSession();
    void endSession();

    // --- Pure parsing helpers (unit-testable) ---
    // Xray StatsService JSON: cumulative counters since engine start.
    // Updates lastDown/lastUp and yields the positive delta (a counter
    // reset after an engine restart counts from zero again).
    // Returns false when neither counter is present in the payload.
    static bool parseXrayStats(const QByteArray &json, quint64 &lastDown, quint64 &lastUp,
                               quint64 &deltaIn, quint64 &deltaOut);
    // nettop output lines ("<time> <name>.<pid> <bytes_in> <bytes_out> ..."):
    // cumulative per-process counters for the watched pids only.
    static void parseNettopSample(const QString &text, const QSet<qint64> &pids,
                                  QHash<qint64, QPair<quint64, quint64>> &lastProcBytes,
                                  quint64 &deltaIn, quint64 &deltaOut);

signals:
    void trafficChanged();

private slots:
    void sampleTraffic();
    void parseTrafficSample();

private:
    void startNettopSample();

    ProcessManager *m_proc = nullptr;
    QProcess *m_trafficProc = nullptr;
    QTimer *m_timer = nullptr;
    bool m_active = false;
    qint64 m_lastSampleMs = 0;
    quint64 m_downTotal = 0;
    quint64 m_upTotal = 0;
    double m_downRate = 0.0;
    double m_upRate = 0.0;
    QSet<qint64> m_samplePids;
    QHash<qint64, QPair<quint64, quint64>> m_lastProcBytes;
    bool m_sampleFromXray = false; // last sample came from the Xray StatsService API
    bool m_samplePrimed = false;   // first sample of a session only sets baselines
    quint64 m_lastXrayDown = 0;
    quint64 m_lastXrayUp = 0;
    QString m_engineName;
};
