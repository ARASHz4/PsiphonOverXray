#include "PingManager.h"

#include "Version.h"

#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QProcess>
#include <QTcpSocket>
#include <QTimer>

PingManager::PingManager(QObject *parent)
    : QObject(parent), m_proc(new QProcess(this)), m_net(new QNetworkAccessManager(this))
{
    m_proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_proc, &QProcess::readyReadStandardOutput, this, [this]() {
        emit logLine(QStringLiteral("[ping] ") + QString::fromUtf8(m_proc->readAllStandardOutput()).trimmed());
    });
    m_net->setProxy(QNetworkProxy(QNetworkProxy::Socks5Proxy, QStringLiteral("127.0.0.1"), kPort));
    connect(m_net, &QNetworkAccessManager::finished, this, [this](QNetworkReply *reply) { onReply(reply); });
}

void PingManager::pingRow(int row)
{
    m_allActive = false;
    m_endRow = -1;
    startRow(row);
}

void PingManager::pingAll(int rowCount)
{
    if (rowCount <= 0)
        return;
    m_allActive = true;
    m_nextRow = 0;
    m_endRow = rowCount - 1;
    startRow(0);
}

void PingManager::pingRange(int firstRow, int count)
{
    if (count <= 0)
        return;
    m_allActive = true;
    m_nextRow = firstRow;
    m_endRow = firstRow + count - 1;
    startRow(firstRow);
}

void PingManager::stop()
{
    m_allActive = false;
    m_endRow = -1;
    if (m_reply) {
        auto *old = m_reply;
        m_reply = nullptr;
        old->disconnect();
        old->abort();
        old->deleteLater();
    }
    stopTestProcess();
    m_currentRow = -1;
}

void PingManager::stopTestProcess()
{
    if (m_probe) {
        auto *probe = m_probe;
        m_probe = nullptr;
        probe->disconnect();
        probe->abort();
        probe->deleteLater();
    }
    if (m_proc && m_proc->state() != QProcess::NotRunning) {
        m_proc->terminate();
        if (!m_proc->waitForFinished(2000)) {
            m_proc->kill();
            m_proc->waitForFinished(3000);
        }
    }
}

void PingManager::finishRow(bool ok, bool timedOut, qint64 ms)
{
    stopTestProcess();
    const int row = m_currentRow;
    emit rowFinished(row, ok, timedOut, ok ? ms : 0);
    if (m_allActive)
        startRow(++m_nextRow);
}

void PingManager::startRow(int row)
{
    if (row < 0 || (m_allActive && m_endRow >= 0 && row > m_endRow)) {
        m_allActive = false;
        m_endRow = -1;
        emit allFinished();
        return;
    }

    if (m_reply) {
        auto *old = m_reply;
        m_reply = nullptr;
        old->disconnect();
        old->abort();
        old->deleteLater();
    }
    stopTestProcess();
    m_currentRow = row;
    m_attempts = 0;
    m_successes = 0;
    m_bestMs = -1;
    m_timedOut = false;
    emit rowStarted(row);

    QString binPath;
    QStringList args;
    if (!m_provider || !m_provider(row, binPath, args)) {
        finishRow(false, false, 0);
        return;
    }
    m_proc->start(binPath, args);
    if (!m_proc->waitForStarted(3000)) {
        finishRow(false, false, 0);
        return;
    }
    emit engineStarted(row);
    // Do not fire the request right after spawn — poll the SOCKS5 greeting
    // until the test engine actually listens (Xray needs ~100ms+; firing
    // immediately gets ConnectionRefused and fails the ping).
    m_probeTimer.start(); // deadline is per-row, not per probe retry
    startProbe();
}

void PingManager::startProbe()
{
    if (m_probe) {
        auto *old = m_probe;
        m_probe = nullptr;
        old->disconnect();
        old->abort();
        old->deleteLater();
    }
    auto *socket = new QTcpSocket(this);
    m_probe = socket;
    connect(socket, &QTcpSocket::connected, this, [this, socket]() {
        socket->write(QByteArray("\x05\x01\x00", 3)); // VER, NMETHODS=1, NO-AUTH
    });
    connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
        const QByteArray data = socket->readAll();
        if (data.size() >= 2 && data.at(0) == '\x05') { // server selected NO-AUTH: ready
            socket->disconnect();
            socket->abort();
            socket->deleteLater();
            if (m_probe == socket)
                m_probe = nullptr;
            issueRequest();
        }
    });
    connect(socket, &QTcpSocket::errorOccurred, this, [this, socket](QAbstractSocket::SocketError) {
        if (m_probe == socket) {
            m_probe = nullptr;
            socket->deleteLater();
        }
        if (!m_proc || m_proc->state() != QProcess::Running ||
            m_probeTimer.elapsed() >= kTimeoutMs) {
            // Engine died or never came up: fail this row (chain continues).
            finishRow(false, false, 0);
            return;
        }
        const int rowAtError = m_currentRow;
        QTimer::singleShot(50, this, [this, rowAtError]() {
            if (m_currentRow == rowAtError)
                startProbe();
        });
    });
    socket->connectToHost(QStringLiteral("127.0.0.1"), kPort);
}

void PingManager::issueRequest()
{
    ++m_attempts;
    m_timer.start();
    QNetworkRequest req(QUrl(QStringLiteral("https://www.gstatic.com/generate_204")));
    req.setTransferTimeout(kTimeoutMs);
    req.setRawHeader("User-Agent", ("PsiphonOverXray/" + QStringLiteral(APP_VERSION)).toUtf8());
    m_reply = m_net->get(req);
    if (m_reply->isFinished()) {
        // Finished synchronously inside get() (before assignment): handle now.
        auto *done = m_reply;
        m_reply = nullptr;
        onReply(done);
    }
}

void PingManager::onReply(QNetworkReply *reply)
{
    if (!reply)
        return;
    if (m_reply && reply != m_reply)
        return; // stale reply from a superseded test
    m_reply = nullptr;
    const qint64 ms = m_timer.elapsed();
    const bool ok = reply->error() == QNetworkReply::NoError;
    const bool timedOut = !ok && (reply->error() == QNetworkReply::TimeoutError || ms >= kTimeoutMs);
    if (timedOut)
        m_timedOut = true;
    reply->deleteLater();

    // Two GETs through the proxy, keep the minimum
    // (the first one also warms DNS/TLS). One retry after a failure.
    if (ok) {
        if (m_bestMs < 0 || ms < m_bestMs)
            m_bestMs = ms;
        ++m_successes;
        if (m_successes < 2) {
            issueRequest();
            return;
        }
    } else if (m_successes > 0) {
        // First GET succeeded, the warm-up second one blipped: keep the result.
    } else if (m_attempts < 2) {
        const int rowAtFailure = m_currentRow;
        QTimer::singleShot(500, this, [this, rowAtFailure]() {
            if (m_currentRow == rowAtFailure && m_proc &&
                m_proc->state() == QProcess::Running)
                issueRequest();
        });
        return;
    }

    const bool success = m_successes > 0;
    finishRow(success, !success && m_timedOut, success ? m_bestMs : 0);
}
