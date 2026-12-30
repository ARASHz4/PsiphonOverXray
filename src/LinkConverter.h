#pragma once

#include <QJsonObject>
#include <QString>

// Which core engine a config belongs to.
enum class CoreEngine { Xray, SingBox };

// Converts a share link (vless / vmess / trojan / ss / http / socks /
// hysteria2 / tuic / anytls) or a single JSON config into an outbound object
// for the proper engine (Xray or sing-box).
class LinkConverter {
public:
    static bool buildOutbound(const QString &link, CoreEngine &engine, QJsonObject &out, QString &error);
    static bool outboundFromJsonText(const QString &text, CoreEngine &engine, QJsonObject &out, QString &error);
    // Scans free-form text (e.g. a pasted channel post) for every config it
    // contains — share-link URIs and JSON config objects, in order — and
    // returns the validated payloads (URI text or JSON substring), with
    // exact duplicates within the text collapsed. Surrounding prose and
    // web URLs without an explicit port are ignored. Sets *error to the
    // first conversion error seen (may stay empty when only junk matched).
    static QStringList extractConfigPayloads(const QString &text, QString &error);
    static QString percentDecode(const QString &s);
};
