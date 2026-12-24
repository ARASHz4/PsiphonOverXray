#include "PingManager.h"

#include "Version.h"

#include "ProcessManager.h"

#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QProcess>
#include <QTcpSocket>
#include <QTimer>

struct PingManager::Job {
    int row = -1;
    int port = 0;
    QProcess *proc = nullptr;
    QNetworkAccessManager *net = nullptr;
    QNetworkReply *reply = nullptr;
    QTcpSocket *probe = nullptr;
    QElapsedTimer probeTimer;
    QElapsedTimer timer;
    int attempts = 0;
    int successes = 0;
    qint64 bestMs = -1;
    bool timedOut = false;
};

PingManager::PingManager(QObject *parent) : QObject(parent)
{
}

PingManager::~PingManager()
{
    stop();
}

PingManager::Job *PingManager::jobForRow(int row) const
{
    return m_jobs.value(row, nullptr);
}

int PingManager::allocatePort() const
{
    for (int i = 0; i < kMaxConcurrent; ++i) {
        const int port = kPort + i;
        bool used = false;
        for (const Job *job : m_jobs)
            used |= job->port == port;
        for (const auto &dying : m_dying)
            used |= dying.second == port;
        if (!used)
            return port;
    }
    return -1;
}

void PingManager::pingRow(int row)
{
    m_allActive = false;
    if (row < 0 || m_jobs.contains(row) || m_queue.contains(row))
        return;
    m_queue.enqueue(row);
    pumpQueue();
}

void PingManager::pingAll(int rowCount)
{
    if (rowCount <= 0)
        return;
    m_allActive = true;
    for (int row = 0; row < rowCount; ++row) {
        if (!m_jobs.contains(row) && !m_queue.contains(row))
            m_queue.enqueue(row);
    }
    pumpQueue();
}

void PingManager::pingRange(int firstRow, int count)
{
    if (count <= 0)
        return;
    m_allActive = true;
    for (int row = firstRow; row < firstRow + count; ++row) {
        if (!m_jobs.contains(row) && !m_queue.contains(row))
            m_queue.enqueue(row);
    }
    pumpQueue();
}

void PingManager::stop()
{
    m_allActive = false;
    m_queue.clear();
    const QList<Job *> jobs = m_jobs.values();
    m_jobs.clear();
    for (Job *job : jobs) {
        cleanupJob(job);
        delete job;
    }
}

void PingManager::pumpQueue()
{
    while (!m_queue.isEmpty() && m_jobs.size() < kMaxConcurrent) {
        const int port = allocatePort();
        if (port < 0)
            break; // all slots busy or still terminating
        const int row = m_queue.dequeue();
        startJob(row);
    }
    if (m_allActive && m_queue.isEmpty() && m_jobs.isEmpty()) {
        m_allActive = false;
        emit allFinished();
    }
}

void PingManager::cleanupJob(Job *job)
{
    if (job->reply) {
        auto *reply = job->reply;
        job->reply = nullptr;
        reply->disconnect();
        reply->abort();
        reply->deleteLater();
    }
    if (job->probe) {
        auto *probe = job->probe;
        job->probe = nullptr;
        probe->disconnect();
        probe->abort();
        probe->deleteLater();
    }
    if (job->net) {
        job->net->disconnect();
        job->net->deleteLater();
        job->net = nullptr;
    }
    if (job->proc) {
        QProcess *proc = job->proc;
        job->proc = nullptr;
        if (proc->state() != QProcess::NotRunning) {
            // Terminate async: the port stays reserved (in m_dying) until
            // the process is really gone, so the next job cannot collide
            // with a half-dead predecessor on the same port.
            m_dying.append({proc, job->port});
            connect(proc, &QProcess::finished, this, [this, proc](int, QProcess::ExitStatus) {
                for (int i = 0; i < m_dying.size(); ++i) {
                    if (m_dying.at(i).first == proc) {
                        m_dying.removeAt(i);
                        break;
                    }
                }
                proc->deleteLater();
                pumpQueue();
            });
            proc->terminate();
            QTimer::singleShot(3000, proc, [proc]() {
                if (proc->state() != QProcess::NotRunning)
                    proc->kill();
            });
        } else {
            proc->deleteLater();
        }
    }
}

void PingManager::finishJob(Job *job, bool ok, bool timedOut, qint64 ms)
{
    const int row = job->row;
    m_jobs.remove(row);
    cleanupJob(job);
    delete job;
    emit rowFinished(row, ok, timedOut, ok ? ms : 0);
    pumpQueue();
}

void PingManager::startJob(int row)
{
    const int port = allocatePort();
    if (port < 0) {
        m_queue.prepend(row);
        return;
    }
    auto *job = new Job();
    job->row = row;
    job->port = port;
    job->proc = new QProcess(this);
    prepareHiddenConsoleProcess(job->proc);
    job->proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(job->proc, &QProcess::readyReadStandardOutput, this, [this, proc = job->proc]() {
        emit logLine(QStringLiteral("[ping] ") + QString::fromUtf8(proc->readAllStandardOutput()).trimmed());
    });
    job->net = new QNetworkAccessManager(this);
    job->net->setProxy(QNetworkProxy(QNetworkProxy::Socks5Proxy, QStringLiteral("127.0.0.1"), port));
    connect(job->net, &QNetworkAccessManager::finished, this, [this, row](QNetworkReply *reply) {
        if (Job *j = jobForRow(row))
            onReply(j, reply);
        else
            reply->deleteLater();
    });
    m_jobs.insert(row, job);

    emit rowStarted(row);
    QString binPath;
    QStringList args;
    if (!m_provider || !m_provider(row, port, binPath, args)) {
        finishJob(job, false, false, 0);
        return;
    }
    job->proc->start(binPath, args);
    if (!job->proc->waitForStarted(3000)) {
        finishJob(job, false, false, 0);
        return;
    }
    emit engineStarted(row);
    // Do not fire the request right after spawn — poll the SOCKS5 greeting
    // until the test engine actually listens (Xray needs ~100ms+; firing
    // immediately gets ConnectionRefused and fails the ping).
    job->probeTimer.start(); // deadline is per-job, not per probe retry
    startProbe(job);
}

void PingManager::startProbe(Job *job)
{
    if (job->probe) {
        auto *old = job->probe;
        job->probe = nullptr;
        old->disconnect();
        old->abort();
        old->deleteLater();
    }
    auto *socket = new QTcpSocket(this);
    job->probe = socket;
    const int row = job->row;
    connect(socket, &QTcpSocket::connected, this, [socket]() {
        socket->write(QByteArray("\x05\x01\x00", 3)); // VER, NMETHODS=1, NO-AUTH
    });
    connect(socket, &QTcpSocket::readyRead, this, [this, socket, row]() {
        Job *j = jobForRow(row);
        if (!j)
            return;
        const QByteArray data = socket->readAll();
        if (data.size() >= 2 && data.at(0) == '\x05') { // server selected NO-AUTH: ready
            socket->disconnect();
            socket->abort();
            socket->deleteLater();
            if (j->probe == socket)
                j->probe = nullptr;
            issueRequest(j);
        }
    });
    connect(socket, &QTcpSocket::errorOccurred, this, [this, socket, row](QAbstractSocket::SocketError) {
        Job *j = jobForRow(row);
        if (!j)
            return;
        if (j->probe == socket) {
            j->probe = nullptr;
            socket->deleteLater();
        }
        if (!j->proc || j->proc->state() != QProcess::Running ||
            j->probeTimer.elapsed() >= kTimeoutMs) {
            // Engine died or never came up: fail this row (others continue).
            finishJob(j, false, false, 0);
            return;
        }
        QTimer::singleShot(50, this, [this, row]() {
            if (Job *again = jobForRow(row))
                startProbe(again);
        });
    });
    socket->connectToHost(QStringLiteral("127.0.0.1"), job->port);
}

void PingManager::issueRequest(Job *job)
{
    ++job->attempts;
    job->timer.start();
    QNetworkRequest req(QUrl(QStringLiteral("https://www.gstatic.com/generate_204")));
    req.setTransferTimeout(kTimeoutMs);
    req.setRawHeader("User-Agent", ("PsiphonOverXray/" + QStringLiteral(APP_VERSION)).toUtf8());
    job->reply = job->net->get(req);
    if (job->reply->isFinished()) {
        // Finished synchronously inside get() (before assignment): handle now.
        auto *done = job->reply;
        job->reply = nullptr;
        onReply(job, done);
    }
}

void PingManager::onReply(Job *job, QNetworkReply *reply)
{
    if (!reply)
        return;
    if (job->reply && reply != job->reply)
        return; // stale reply from a superseded test
    job->reply = nullptr;
    const qint64 ms = job->timer.elapsed();
    const bool ok = reply->error() == QNetworkReply::NoError;
    const bool timedOut = !ok && (reply->error() == QNetworkReply::TimeoutError || ms >= kTimeoutMs);
    if (timedOut)
        job->timedOut = true;
    reply->deleteLater();

    // Two GETs through the proxy, keep the minimum
    // (the first one also warms DNS/TLS). One retry after a failure.
    if (ok) {
        if (job->bestMs < 0 || ms < job->bestMs)
            job->bestMs = ms;
        ++job->successes;
        if (job->successes < 2) {
            issueRequest(job);
            return;
        }
    } else if (job->successes > 0) {
        // First GET succeeded, the warm-up second one blipped: keep the result.
    } else if (job->attempts < 2) {
        const int row = job->row;
        QTimer::singleShot(500, this, [this, row]() {
            if (Job *j = jobForRow(row)) {
                if (j->proc && j->proc->state() == QProcess::Running)
                    issueRequest(j);
            }
        });
        return;
    }

    const bool success = job->successes > 0;
    finishJob(job, success, !success && job->timedOut, success ? job->bestMs : 0);
}
