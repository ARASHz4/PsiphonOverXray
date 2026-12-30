#include "ProcessManager.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>

#include "tun/TunBackend.h"

namespace {
// Chunked wait that pumps events so the window stays responsive while a
// process is terminating (same pattern as the TUN backend waits). Used only
// on paths that must guarantee the process is dead before returning —
// quit/disconnect — without freezing the UI in a plain waitForFinished.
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
} // namespace

void ProcessManager::handleProcessOutput(QProcess *p)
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
        emit output(line);
        if (p == m_xray) {
            // Ring buffer for the startup-failure dialog (last 20 lines).
            m_recentEngineLines.append(line);
            while (m_recentEngineLines.size() > 20)
                m_recentEngineLines.removeFirst();
        }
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
                emit connectedRegion(match.captured(1));
        }
    }
}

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
        prepareHiddenConsoleProcess(p);
        p->setProcessChannelMode(QProcess::MergedChannels);
        connect(p, &QProcess::readyReadStandardOutput, this, [this, p]() { handleProcessOutput(p); });
        connect(p, &QProcess::stateChanged, this, [this](QProcess::ProcessState) { emit stateChanged(); });
    }
    // Async restart machinery: terminate() now, start again from the
    // finished signal; force-kill if the process ignores SIGTERM for 3s.
    // No waitForFinished() anywhere on these paths (UI thread stays live).
    m_engineKillTimer = new QTimer(this);
    m_engineKillTimer->setSingleShot(true);
    m_engineKillTimer->setInterval(3000);
    connect(m_engineKillTimer, &QTimer::timeout, this, [this]() {
        if (m_xray->state() != QProcess::NotRunning)
            m_xray->kill();
    });
    connect(m_xray, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus status) {
        m_engineKillTimer->stop();
        if (m_engineRestartPending) {
            m_engineRestartPending = false;
            startEngine(m_pendingEngineBinary, m_pendingEngineArgs);
            return;
        }
        // Unintentional exit shortly after start (config rejected, crash,
        // port busy...): surface the engine's last output in a dialog
        // instead of silently flipping the UI back to disconnected.
        // Intentional stops and watchdog-aged deaths are excluded, and
        // repeats are throttled to one dialog per minute.
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        const bool failed = status == QProcess::CrashExit || exitCode != 0;
        if (!m_engineStopIntentional && failed && m_engineStartedMs > 0
            && now - m_engineStartedMs < 10000 && now - m_lastStartupFailNotifyMs > 60000) {
            m_engineStartedMs = 0;
            m_lastStartupFailNotifyMs = now;
            QString details = m_recentEngineLines.join(QLatin1Char('\n'));
            if (details.isEmpty())
                details = QStringLiteral("exit code %1").arg(exitCode);
            emit engineStartupFailed(details);
        }
    });
    m_psiphonKillTimer = new QTimer(this);
    m_psiphonKillTimer->setSingleShot(true);
    m_psiphonKillTimer->setInterval(3000);
    connect(m_psiphonKillTimer, &QTimer::timeout, this, [this]() {
        if (m_psiphon->state() != QProcess::NotRunning)
            m_psiphon->kill();
    });
    connect(m_psiphon, &QProcess::finished, this, [this](int, QProcess::ExitStatus) {
        m_psiphonKillTimer->stop();
        if (!m_psiphonRestartPending)
            return;
        m_psiphonRestartPending = false;
        startPsiphon(m_pendingPsiphonBinary, m_pendingPsiphonConfig, m_pendingPsiphonWorkDir);
    });
    connect(m_xray, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        emit output(QStringLiteral("Engine process error (failed to start?) — see log above."));
    });
    connect(m_psiphon, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        emit output(QStringLiteral("Psiphon process error (failed to start?) — see log above."));
    });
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
    // Starting counts too: async restarts pass through Starting for a
    // moment and must not flicker the UI to "disconnected"/end the session.
    return m_xray->state() == QProcess::Running || m_xray->state() == QProcess::Starting
           || tunRunning();
}

bool ProcessManager::psiphonRunning() const
{
    return m_psiphon->state() == QProcess::Running || m_psiphon->state() == QProcess::Starting;
}

void prepareHiddenConsoleProcess(QProcess *process)
{
#if defined(Q_OS_WIN)
    if (process) {
        process->setCreateProcessArgumentsModifier(
            [](QProcess::CreateProcessArguments *args) { args->flags |= 0x08000000; }); // CREATE_NO_WINDOW
    }
#else
    Q_UNUSED(process);
#endif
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
    // Last resort: the OS PATH search (QStandardPaths is OS-aware: it
    // appends .exe/PATHEXT on Windows and searches PATH everywhere). This
    // finds e.g. a distro-packaged tun2proxy in /usr/bin on Linux that the
    // fixed candidates above miss. Bundled copies win by coming first, so
    // version reporting (About page) shows the binaries the app drives.
    const QString inPath = QStandardPaths::findExecutable(name);
    if (!inPath.isEmpty())
        return inPath;
    return QString();
}

bool ProcessManager::startPsiphon(const QString &binaryPath, const QString &configPath,
                                  const QString &workDir)
{
    if (m_psiphon->state() != QProcess::NotRunning)
        return true;
    m_psiphonRestartPending = false;
    m_psiphon->setWorkingDirectory(workDir);
    m_psiphon->start(binaryPath, {QStringLiteral("-config"), configPath});
    // Async: a process that fails to launch reports via errorOccurred and
    // lands back in NotRunning; stateChanged keeps the UI in sync.
    return m_psiphon->state() != QProcess::NotRunning;
}

void ProcessManager::restartPsiphon(const QString &binaryPath, const QString &configPath,
                                    const QString &workDir)
{
    if (m_psiphon->state() == QProcess::NotRunning) {
        startPsiphon(binaryPath, configPath, workDir);
        return;
    }
    // Terminate now; the finished handler starts the pending instance.
    // Latest request wins if the user switches country again mid-restart.
    m_pendingPsiphonBinary = binaryPath;
    m_pendingPsiphonConfig = configPath;
    m_pendingPsiphonWorkDir = workDir;
    m_psiphonRestartPending = true;
    m_psiphon->terminate();
    m_psiphonKillTimer->start();
}

bool ProcessManager::startEngine(const QString &binaryPath, const QStringList &args)
{
    if (m_xray->state() != QProcess::NotRunning)
        return true;
    m_engineRestartPending = false;
    m_engineStopIntentional = false;
    m_recentEngineLines.clear();
    m_xray->start(binaryPath, args);
    if (m_xray->state() == QProcess::NotRunning)
        return false;
    m_engineStartedMs = QDateTime::currentMSecsSinceEpoch();
    return true;
}

void ProcessManager::restartEngine(const QString &binaryPath, const QStringList &args)
{
    if (m_xray->state() == QProcess::NotRunning) {
        startEngine(binaryPath, args);
        return;
    }
    m_pendingEngineBinary = binaryPath;
    m_pendingEngineArgs = args;
    m_engineRestartPending = true;
    m_xray->terminate();
    m_engineKillTimer->start();
}

void ProcessManager::stopPsiphon()
{
    // Intentional stop: cancel any pending async restart first so the
    // finished handler does not resurrect the process. Termination is
    // asynchronous (same machinery as restartPsiphon): terminate now, the
    // kill timer force-kills after 3s if SIGTERM is ignored. The previous
    // plain waitForFinished(3000)+kill+wait froze the UI thread for up to
    // 6 seconds on every Psiphon toggle-off. Callers must not assume the
    // process is already dead on return; stateChanged reports the exit.
    m_psiphonRestartPending = false;
    if (m_psiphon->state() != QProcess::NotRunning) {
        m_psiphon->terminate();
        m_psiphonKillTimer->start();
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
    // Intentional stop (disconnect/quit): cancel pending async restarts.
    m_engineRestartPending = false;
    m_engineStopIntentional = true;
    m_engineKillTimer->stop();
    m_psiphonRestartPending = false;
    m_psiphonKillTimer->stop();
    stopTun(); // remove utun routes before the engine underneath disappears
    for (QProcess *p : {m_psiphon, m_xray}) {
        if (p->state() != QProcess::NotRunning) {
            p->terminate();
            // Synchronous by contract (quit/disconnect must not return
            // while children still hold their ports), but chunked with
            // event pumping so the window does not freeze solid.
            if (!waitWithEvents(*p, 3000)) {
                p->kill();
                waitWithEvents(*p, 3000);
            }
        }
    }
    emit stateChanged();
}
