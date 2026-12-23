#pragma once

#include <QObject>
#include <QString>

// Append-only in-memory log text backing the QML logText property.
// Extracted from AppController (which keeps the logChanged forwarding).
class LogBuffer : public QObject {
    Q_OBJECT

public:
    explicit LogBuffer(QObject *parent = nullptr) : QObject(parent) {}

    const QString &text() const { return m_text; }

    void append(const QString &line)
    {
        if (line.isEmpty())
            return;
        m_text += line + QLatin1Char('\n');
        emit changed();
    }

    void clear()
    {
        m_text.clear();
        emit changed();
    }

signals:
    void changed();

private:
    QString m_text;
};
