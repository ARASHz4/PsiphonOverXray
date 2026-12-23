#include "LibraryManager.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QUrl>
#include <utility>

#include "LinkConverter.h"

LibraryManager::LibraryManager(QObject *parent)
    : QObject(parent)
{
}

void LibraryManager::setPingSuffix(int row, const QString &text)
{
    if (row < 0 || row >= m_links.size())
        return;
    setPingSuffixForPayload(m_links.at(row), text);
}

void LibraryManager::setPingSuffixForPayload(const QString &payload, const QString &text)
{
    if (!payload.isEmpty())
        m_pingByPayload.insert(payload, text);
}

QString LibraryManager::pingSuffixForFlat(int flat) const
{
    if (flat < 0 || flat >= m_links.size())
        return QString();
    return m_pingByPayload.value(m_links.at(flat));
}

void LibraryManager::toggleCollapsed(int entryIndex)
{
    if (entryIndex < 0 || entryIndex >= m_entries.size() || !m_entries.at(entryIndex).isSubscription)
        return;
    const QString url = m_entries.at(entryIndex).url;
    if (m_collapsedSubUrls.contains(url))
        m_collapsedSubUrls.remove(url);
    else
        m_collapsedSubUrls.insert(url);
    emit changed();
}

void LibraryManager::rebuild(int restoreFlatIndex)
{
    m_links.clear();
    for (const Entry &e : std::as_const(m_entries)) {
        if (e.isSubscription) {
            for (const QString &link : e.links)
                m_links.append(link);
        } else {
            m_links.append(e.payload);
        }
    }
    // Ping results intentionally survive rebuilds: they are keyed by
    // payload (see pingSuffixForFlat), so deletions/additions/updates
    // keep each remaining config's own result instead of clearing all
    // of them or shifting them onto the wrong rows.
    m_selectedFlat = (restoreFlatIndex >= 0 && restoreFlatIndex < m_links.size()) ? restoreFlatIndex : -1;
    emit changed();
}

void LibraryManager::persist() const
{
    QJsonArray arr;
    for (const Entry &e : std::as_const(m_entries)) {
        QJsonObject o;
        if (e.isSubscription) {
            o.insert(QStringLiteral("type"), QStringLiteral("subscription"));
            o.insert(QStringLiteral("url"), e.url);
            QJsonArray links;
            for (const QString &l : e.links)
                links.append(l);
            o.insert(QStringLiteral("links"), links);
        } else {
            o.insert(QStringLiteral("type"), QStringLiteral("single"));
            o.insert(QStringLiteral("payload"), e.payload);
        }
        arr.append(o);
    }
    QSettings settings;
    settings.setValue(QStringLiteral("libraryEntries"),
                      QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)));
    settings.setValue(QStringLiteral("configLinks"), m_links);
    settings.sync();
}

void LibraryManager::load(const AppSettingsData &saved)
{
    m_entries.clear();
    QSettings settings;
    const QString json = settings.value(QStringLiteral("libraryEntries")).toString();
    bool loaded = false;
    if (!json.isEmpty()) {
        const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
        if (doc.isArray()) {
            const QJsonArray arr = doc.array();
            for (const QJsonValue &v : std::as_const(arr)) {
                const QJsonObject o = v.toObject();
                Entry e;
                if (o.value(QStringLiteral("type")).toString() == QStringLiteral("subscription")) {
                    e.isSubscription = true;
                    e.url = o.value(QStringLiteral("url")).toString();
                    const QJsonArray links = o.value(QStringLiteral("links")).toArray();
                    for (const QJsonValue &lv : std::as_const(links))
                        e.links.append(lv.toString());
                    m_entries.append(e);
                    loaded = true;
                } else if (o.value(QStringLiteral("type")).toString() == QStringLiteral("single")) {
                    e.isSubscription = false;
                    e.payload = o.value(QStringLiteral("payload")).toString();
                    if (!e.payload.isEmpty()) {
                        m_entries.append(e);
                        loaded = true;
                    }
                }
            }
        }
    }
    if (!loaded) {
        for (const QString &link : saved.configLinks) {
            Entry e;
            e.isSubscription = false;
            e.payload = link;
            m_entries.append(e);
        }
    }
    rebuild(saved.selectedConfigIndex);
}

void LibraryManager::replaceEntryLinks(int entryIndex, const QStringList &links)
{
    if (entryIndex < 0 || entryIndex >= m_entries.size())
        return;
    m_entries[entryIndex].links = links;
    emit changed();
}

bool LibraryManager::removeEntry(int entryIndex)
{
    if (entryIndex < 0 || entryIndex >= m_entries.size())
        return false;
    m_entries.removeAt(entryIndex);
    emit changed();
    return true;
}

bool LibraryManager::removeConfigAtFlat(int flat)
{
    if (flat < 0 || flat >= m_links.size())
        return false;
    int counter = 0;
    for (int e = 0; e < m_entries.size(); ++e) {
        Entry &entry = m_entries[e];
        const int cnt = entry.isSubscription ? entry.links.size() : 1;
        if (flat < counter + cnt) {
            const int within = flat - counter;
            if (entry.isSubscription) {
                entry.links.removeAt(within);
                if (entry.links.isEmpty())
                    m_entries.removeAt(e);
            } else {
                m_entries.removeAt(e);
            }
            emit changed();
            return true;
        }
        counter += cnt;
    }
    return false;
}

int LibraryManager::flatStartForEntry(int entryIndex) const
{
    int start = 0;
    for (int i = 0; i < entryIndex && i < m_entries.size(); ++i)
        start += m_entries.at(i).isSubscription ? m_entries.at(i).links.size() : 1;
    return start;
}

int LibraryManager::entryIndexForFlat(int flat) const
{
    int counter = 0;
    for (int e = 0; e < m_entries.size(); ++e) {
        const int cnt = m_entries.at(e).isSubscription ? m_entries.at(e).links.size() : 1;
        if (flat < counter + cnt)
            return e;
        counter += cnt;
    }
    return -1;
}

QString LibraryManager::displayNameForLink(const QString &link)
{
    const QUrl u(link);
    const QString remark = LinkConverter::percentDecode(u.fragment());
    if (!remark.isEmpty())
        return remark;
    return QStringLiteral("%1://%2:%3").arg(u.scheme(), u.host(), QString::number(u.port()));
}
