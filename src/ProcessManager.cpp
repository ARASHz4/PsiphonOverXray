#include "ProcessManager.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>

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
    m_psiphon->setProperty("isPsiphon", true);
    for (QProcess *p : {m_xray, m_psiphon}) {
        p->setProcessChannelMode(QProcess::MergedChannels);
        connect(p, &QProcess::readyReadStandardOutput, this, [this, p]() { onReadyRead(this, p); });
        connect(p, &QProcess::stateChanged, this, [this](QProcess::ProcessState) { emit stateChanged(); });
    }
}

bool ProcessManager::xrayRunning() const
{
    return m_xray->state() == QProcess::Running;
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

void ProcessManager::stopAll()
{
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
