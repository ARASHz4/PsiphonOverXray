#include "ProcessManager.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>

#include "tun/TunBackend.h"

namespace {
void onReadyRead(ProcessManager *self, QProcess *p)
{
    // Buffer partial lines: notices must be matched per complete line.
    QString buf = p->property("lineBuffer").toString() +
                  QString::fromUtf8(p->readAllStandardOutput());
    const QStringList lines = buf.split(QLatin1Char('\n'));
    p->setProperty("lineBuffer", lines.last());
    static const QRegularExpression re(QStringLiteral("\"serverRegion\"\\s*:\\s*\"([A-Z]+)\""));
    for (int i = 0; i < lines.size() - 1; ++i) {
        const QString line = lines.at(i).trimmed();
        if (line.isEmpty())
            continue;
        emit self->output(line);
        // The sudo TUN core's output also goes to its log file (the UI log
        // alone is not enough to debug a dead tunnel afterwards).
        const QString tunLog = p->property("tunLogPath").toString();
        if (!tunLog.isEmpty()) {
            QFile lf(tunLog);
            if (lf.open(QIODevice::WriteOnly | QIODevice::Append)) {
                lf.write(line.toUtf8());
                lf.write("\n");
            }
        }
        // Psiphon emits a ConnectedServerRegion notice once its tunnel is up.
        if (p->property("isPsiphon").toBool()) {
            const auto match = re.match(line);
            if (match.hasMatch())
                emit self->connectedRegion(match.captured(1));
        }
    }
}
} // namespace

ProcessManager::ProcessManager(QObject *parent)
    : QObject(parent), m_xray(new QProcess(this)), m_psiphon(new QProcess(this))
{
    m_tunState.proc = new QProcess(this);
    m_tunState.timer = new QTimer(this);
    connect(m_tunState.timer, &QTimer::timeout, this, &ProcessManager::checkTunAlive);
    // Platform TUN backend (Mac/Linux/Windows are separate classes in
    // src/tun/); all elevated launch/pid/DNS logic lives there.
    m_tunBackend = createTunBackend(&m_tunState, QString(),
                                    [this](const QString &line) { emit output(line); },
                                    [this]() { emit stateChanged(); });
    m_psiphon->setProperty("isPsiphon", true);
    for (QProcess *p : {m_xray, m_psiphon, m_tunState.proc}) {
        p->setProcessChannelMode(QProcess::MergedChannels);
        connect(p, &QProcess::readyReadStandardOutput, this, [this, p]() { onReadyRead(this, p); });
        connect(p, &QProcess::stateChanged, this, [this](QProcess::ProcessState) { emit stateChanged(); });
    }
}

ProcessManager::~ProcessManager()
{
    delete m_tunBackend;
}

qint64 ProcessManager::xrayPid() const
{
    return m_xray->state() == QProcess::Running ? m_xray->processId() : -1;
}

qint64 ProcessManager::psiphonPid() const
{
    return m_psiphon->state() == QProcess::Running ? m_psiphon->processId() : -1;
}

qint64 ProcessManager::tunPid() const
{
    return m_tunState.childPid > 0 ? m_tunState.childPid : m_tunState.pid;
}

bool ProcessManager::engineIsXray() const
{
    return QFileInfo(m_xray->program()).fileName() == QStringLiteral("xray");
}

bool ProcessManager::xrayRunning() const
{
    // The TUN pre-core counts as part of the engine: tunnel traffic flows
    // through it, so the UI must not report "disconnected" while it is up.
    return m_xray->state() == QProcess::Running || tunRunning();
}

bool ProcessManager::psiphonRunning() const
{
    return m_psiphon->state() == QProcess::Running;
}

QString ProcessManager::findBinary(const QString &name) const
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
#if defined(Q_OS_WIN)
        const QFileInfo fiExe(c + QStringLiteral(".exe"));
        if (fiExe.exists())
            return fiExe.absoluteFilePath();
#endif
    }
    return QString();
}

bool ProcessManager::startXray(const QString &binaryPath, const QString &configPath)
{
    if (m_xray->state() == QProcess::Running)
        return true;
    m_xray->start(binaryPath, {QStringLiteral("run"), QStringLiteral("-config"), configPath});
    return m_xray->waitForStarted(3000);
}

bool ProcessManager::startPsiphon(const QString &binaryPath, const QString &configPath,
                                  const QString &workDir)
{
    if (m_psiphon->state() == QProcess::Running)
        return true;
    m_psiphon->setWorkingDirectory(workDir);
    m_psiphon->start(binaryPath, {QStringLiteral("-config"), configPath});
    return m_psiphon->waitForStarted(3000);
}

void ProcessManager::restartPsiphon(const QString &binaryPath, const QString &configPath,
                                    const QString &workDir)
{
    if (m_psiphon->state() == QProcess::Running) {
        m_psiphon->terminate();
        if (!m_psiphon->waitForFinished(3000)) {
            m_psiphon->kill();
            m_psiphon->waitForFinished(3000);
        }
    }
    startPsiphon(binaryPath, configPath, workDir);
}

void ProcessManager::restartXray(const QString &binaryPath, const QString &configPath)
{
    if (m_xray->state() == QProcess::Running) {
        m_xray->terminate();
        if (!m_xray->waitForFinished(3000)) {
            m_xray->kill();
            m_xray->waitForFinished(3000);
        }
    }
    startXray(binaryPath, configPath);
}

bool ProcessManager::startEngine(const QString &binaryPath, const QStringList &args)
{
    if (m_xray->state() == QProcess::Running)
        return true;
    m_xray->start(binaryPath, args);
    return m_xray->waitForStarted(3000);
}

void ProcessManager::restartEngine(const QString &binaryPath, const QStringList &args)
{
    if (m_xray->state() == QProcess::Running) {
        m_xray->terminate();
        if (!m_xray->waitForFinished(3000)) {
            m_xray->kill();
            m_xray->waitForFinished(3000);
        }
    }
    startEngine(binaryPath, args);
}

void ProcessManager::stopPsiphon()
{
    if (m_psiphon->state() != QProcess::NotRunning) {
        m_psiphon->terminate();
        if (!m_psiphon->waitForFinished(3000)) {
            m_psiphon->kill();
            m_psiphon->waitForFinished(3000);
        }
    }
    emit stateChanged();
}

// --- TUN pre-core: delegated to the per-platform backend (src/tun/) ---

bool ProcessManager::tunRunning() const
{
    return m_tunBackend && m_tunBackend->tunRunning();
}

void ProcessManager::checkTunAlive()
{
    if (m_tunBackend)
        m_tunBackend->checkAlive();
}

bool ProcessManager::ensureTunSudoers(const QString &bundledBinary, QString &error, bool *installAttempted)
{
    if (!m_tunBackend) {
        if (installAttempted)
            *installAttempted = false;
        error = QStringLiteral("TUN backend unavailable on this platform.");
        return false;
    }
    return m_tunBackend->ensureTunSudoers(bundledBinary, error, installAttempted);
}

void ProcessManager::adoptTunPid(qint64 pid)
{
    if (m_tunBackend)
        m_tunBackend->adoptTunPid(pid);
}

bool ProcessManager::ensurePamTid(QString &error)
{
    return m_tunBackend && m_tunBackend->ensurePamTid(error);
}

void ProcessManager::removeInstalledHelper()
{
    if (m_tunBackend)
        m_tunBackend->removeInstalledHelper();
}

bool ProcessManager::startTun(const QString &binaryPath, const QString &configPath,
                              const QString &logPath, QString &error, bool allowElevatedFallback)
{
    if (!m_tunBackend) {
        error = QStringLiteral("TUN mode is not supported on this platform.");
        return false;
    }
    return m_tunBackend->startTun(binaryPath, configPath, logPath, error, allowElevatedFallback);
}

bool ProcessManager::startTun2Proxy(const QString &binaryPath, int socksPort, const QString &logPath, QString &error,
                                    bool allowElevatedFallback)
{
    if (!m_tunBackend) {
        error = QStringLiteral("tun2proxy TUN is not supported on this platform.");
        return false;
    }
    return m_tunBackend->startTun2Proxy(binaryPath, socksPort, logPath, error, allowElevatedFallback);
}

void ProcessManager::stopTun()
{
    if (m_tunBackend)
        m_tunBackend->stopTun();
}

void ProcessManager::stopAll()
{
    stopTun(); // remove utun routes before the engine underneath disappears
    for (QProcess *p : {m_psiphon, m_xray}) {
        if (p->state() != QProcess::NotRunning) {
            p->terminate();
            if (!p->waitForFinished(3000)) {
                p->kill();
                p->waitForFinished(3000);
            }
        }
    }
    emit stateChanged();
}
