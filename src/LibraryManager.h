#pragma once

#include <QMap>
#include <QObject>
#include <QSet>
#include <QStringList>

#include "AppSettings.h"

// Owns the config library state: entries (subscriptions + singles), the
// flattened link list, selection, per-row ping texts and collapsed groups.
// Pure data + persistence; all orchestration (engine/Psiphon reactions,
// logging, dialogs) stays in AppController, which reads/writes via here.
class LibraryManager : public QObject {
    Q_OBJECT

public:
    struct Entry {
        bool isSubscription = false;
        QString url;           // subscription entries only
        QStringList links;     // subscription entries only
        QString payload;       // single entries only (URI or JSON text)
    };

    explicit LibraryManager(QObject *parent = nullptr);

    const QList<Entry> &entries() const { return m_entries; }
    const QStringList &links() const { return m_links; }
    int selectedFlat() const { return m_selectedFlat; }
    void setSelectedFlat(int flat) { m_selectedFlat = flat; }
    // Ping results are keyed by config payload (not flat index) so they
    // survive deletions/rebuilds and follow their config when rows shift.
    QString pingSuffixForFlat(int flat) const;
    void setPingSuffix(int row, const QString &text);
    void setPingSuffixForPayload(const QString &payload, const QString &text);

    bool isCollapsed(const Entry &entry) const { return m_collapsedSubUrls.contains(entry.url); }
    void toggleCollapsed(int entryIndex);

    void load(const AppSettingsData &saved);
    void persist() const;
    void rebuild(int restoreFlatIndex = -1);

    void appendEntry(const Entry &entry) { m_entries.append(entry); }
    void replaceEntryLinks(int entryIndex, const QStringList &links);
    bool removeEntry(int entryIndex);
    bool removeConfigAtFlat(int flat);
    int flatStartForEntry(int entryIndex) const;
    int entryIndexForFlat(int flat) const;

    static QString displayNameForLink(const QString &link);

signals:
    void changed();

private:
    QList<Entry> m_entries;
    QStringList m_links;
    int m_selectedFlat = -1;
    QMap<QString, QString> m_pingByPayload;
    QSet<QString> m_collapsedSubUrls;
};
