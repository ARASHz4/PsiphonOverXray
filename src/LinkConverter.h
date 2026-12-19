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
    static QString percentDecode(const QString &s);
};
