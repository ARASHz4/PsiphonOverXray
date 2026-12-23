#pragma once

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QString>

// Append-only log text backing the QML logText property, mirrored to a
// persistent file (support dir app.log, set via setFilePath) so a session
// log survives restarts and can be inspected from disk for diagnosis.
class LogBuffer : public QObject {
    Q_OBJECT

public:
    explicit LogBuffer(QObject *parent = nullptr) : QObject(parent) {}

    // Opens the persistent log file in append mode (rotated away when it
    // grows past ~2MB) and writes a session separator line.
    void setFilePath(const QString &path)
    {
        if (QFileInfo(path).size() > 2 * 1024 * 1024)
            QFile::remove(path);
        m_file.setFileName(path);
        if (m_file.open(QIODevice::Append | QIODevice::Text)) {
            const QString header = QStringLiteral("\n===== session %1 =====\n")
                                       .arg(QDateTime::currentDateTime().toString(Qt::ISODate));
            m_file.write(header.toUtf8());
            m_file.flush();
        }
    }

    const QString &text() const { return m_text; }

    void append(const QString &line)
    {
        if (line.isEmpty())
            return;
        m_text += line + QLatin1Char('\n');
        if (m_file.isOpen()) {
            m_file.write(line.toUtf8());
            m_file.write("\n");
            m_file.flush();
        }
        emit changed();
    }

    void clear()
    {
        m_text.clear();
        if (m_file.isOpen()) {
            m_file.resize(0);
            m_file.seek(0);
            m_file.flush();
        }
        emit changed();
    }

signals:
    void changed();

private:
    QString m_text;
    QFile m_file;
};
