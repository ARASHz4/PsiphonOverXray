#pragma once

#include <QElapsedTimer>
#include <QMap>
#include <QObject>
#include <QPair>
#include <QQueue>
#include <QString>
#include <QStringList>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;
class QProcess;
class QTcpSocket;

// Owns the real-delay config ping: temporary engines (Xray/sing-box) on
// local SOCKS ports, a SOCKS5-readiness probe per engine, and the two-GET
// measurement (keep the minimum, one retry). Bulk pings (pingAll /
// pingRange) run up to kMaxConcurrent engines in parallel on distinct
// ports (kPort..kPort+kMaxConcurrent-1); the rest wait in a queue.
// Engine config construction is injected by the owner via
// EngineProvider (row + assigned port); results come back as signals.
class PingManager : public QObject {
    Q_OBJECT

public:
    static constexpr int kPort = 18123;
    static constexpr int kTimeoutMs = 5000;
    static constexpr int kMaxConcurrent = 8;

    // Builds (and writes) the test-engine config for a row on the given
    // SOCKS port; on success returns the binary path and CLI args.
    using EngineProvider = std::function<bool(int row, int port, QString &binaryPath, QStringList &args)>;

    explicit PingManager(QObject *parent = nullptr);
    ~PingManager() override;

    void setEngineProvider(EngineProvider provider) { m_provider = std::move(provider); }
    void pingRow(int row);
    void pingAll(int rowCount);
    void pingRange(int firstRow, int count);
    void stop();

signals:
    void rowStarted(int row);
    void engineStarted(int row);
    void rowFinished(int row, bool ok, bool timedOut, qint64 ms);
    void logLine(const QString &line);
    void allFinished();

private:
    struct Job;

    void pumpQueue();
    void startJob(int row);
    void finishJob(Job *job, bool ok, bool timedOut, qint64 ms);
    void cleanupJob(Job *job);
    void startProbe(Job *job);
    void issueRequest(Job *job);
    void onReply(Job *job, QNetworkReply *reply);
    Job *jobForRow(int row) const;
    int allocatePort() const;

    EngineProvider m_provider;
    QMap<int, Job *> m_jobs; // row -> running job
    QQueue<int> m_queue;     // rows waiting for a free slot
    QList<QPair<QProcess *, int>> m_dying; // terminating engines (port, proc)
    bool m_allActive = false;
};
