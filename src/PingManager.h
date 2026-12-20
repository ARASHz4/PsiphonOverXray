#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;
class QProcess;
class QTcpSocket;

// Owns the real-delay config ping: a temporary engine (Xray/sing-box) on a
// local SOCKS port, a SOCKS5-readiness probe, and the two-GET measurement
// (keep the minimum, one retry). Engine config construction is injected
// by the owner via EngineProvider; results come back as signals.
class PingManager : public QObject {
    Q_OBJECT

public:
    static constexpr int kPort = 18123;
    static constexpr int kTimeoutMs = 5000;

    // Builds (and writes) the test-engine config for a row; on success
    // returns the binary path and CLI args to launch it with.
    using EngineProvider = std::function<bool(int row, QString &binaryPath, QStringList &args)>;

    explicit PingManager(QObject *parent = nullptr);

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
    void startRow(int row);
    void finishRow(bool ok, bool timedOut, qint64 ms);
    void startProbe();
    void issueRequest();
    void onReply(QNetworkReply *reply);
    void stopTestProcess();

    EngineProvider m_provider;
    QProcess *m_proc = nullptr;
    QNetworkAccessManager *m_net = nullptr;
    QNetworkReply *m_reply = nullptr;
    QTcpSocket *m_probe = nullptr;
    QElapsedTimer m_probeTimer;
    QElapsedTimer m_timer;
    int m_currentRow = -1;
    int m_attempts = 0;
    int m_successes = 0;
    qint64 m_bestMs = -1;
    bool m_timedOut = false;
    bool m_allActive = false;
    int m_nextRow = -1;
    int m_endRow = -1;
};
