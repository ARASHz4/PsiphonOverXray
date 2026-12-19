#include "XrayConfigBuilder.h"

#include <QJsonArray>

QJsonObject XrayConfigBuilder::build(const QJsonObject &outbound, int socksPort)
{
    QJsonObject socks;
    socks.insert(QStringLiteral("listen"), QStringLiteral("127.0.0.1"));
    socks.insert(QStringLiteral("port"), socksPort);
    socks.insert(QStringLiteral("protocol"), QStringLiteral("socks"));
    QJsonObject settings;
    settings.insert(QStringLiteral("auth"), QStringLiteral("noauth"));
    settings.insert(QStringLiteral("udp"), true);
    socks.insert(QStringLiteral("settings"), settings);
    socks.insert(QStringLiteral("tag"), QStringLiteral("socks"));

    QJsonObject direct;
    direct.insert(QStringLiteral("tag"), QStringLiteral("direct"));
    direct.insert(QStringLiteral("protocol"), QStringLiteral("freedom"));

    QJsonObject cfg;
    QJsonObject log;
    log.insert(QStringLiteral("loglevel"), QStringLiteral("warning"));
    cfg.insert(QStringLiteral("log"), log);
    cfg.insert(QStringLiteral("inbounds"), QJsonArray{socks});
    cfg.insert(QStringLiteral("outbounds"), QJsonArray{outbound, direct});
    return cfg;
}
