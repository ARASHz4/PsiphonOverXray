#pragma once

#include <QJsonObject>
#include <QString>

// Converts a share link (vless / vmess / trojan / ss) into an Xray outbound object.
class LinkConverter {
public:
    static bool buildOutbound(const QString &link, QJsonObject &out, QString &error);
    static QString percentDecode(const QString &s);
};
