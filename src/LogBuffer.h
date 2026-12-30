#pragma once

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QString>
#include <QTimer>

// Append-only log text backing the QML logText property, mirrored to a
// persistent file (support dir app.log, set via setFilePath) so a session
// log survives restarts and can be inspected from disk for diagnosis.
//
// Appends are batched: each line updates the in-memory text immediately,
// but the file write and the changed() emission are coalesced into one
// flush every 50ms. Engine/Psiphon startup bursts emit dozens of lines at
// once; notifying QML (which rebinds the whole logText) and flushing the
// file per line made those bursts visibly jank the UI thread.
class LogBuffer : public QObject {
    Q_OBJECT

public:
    explicit LogBuffer(QObject *parent = nullptr) : QObject(parent)
    {
        m_flushTimer.setSingleShot(true);
        m_flushTimer.setInterval(50);
        connect(&m_flushTimer, &QTimer::timeout, this, &LogBuffer::flushPending);
    }

    ~LogBuffer() override
    {
        if (m_file.isOpen()) {
            if (!m_pending.isEmpty())
                m_file.write(m_pending.toUtf8());
            m_file.flush();
        }
    }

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
            m_pending += line;
            m_pending += QLatin1Char('\n');
        }
        if (!m_flushTimer.isActive())
            m_flushTimer.start();
    }

    void clear()
    {
        m_flushTimer.stop();
        m_pending.clear();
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
    void flushPending()
    {
        if (m_file.isOpen() && !m_pending.isEmpty()) {
            m_file.write(m_pending.toUtf8());
            m_file.flush();
            m_pending.clear();
        }
        emit changed();
    }

    QString m_text;
    QString m_pending;
    QFile m_file;
    QTimer m_flushTimer;
};
