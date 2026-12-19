#include "SingBoxConfigBuilder.h"

#include <QJsonArray>

QJsonObject SingBoxConfigBuilder::build(const QJsonObject &outbound, int socksPort)
{
    QJsonObject ob = outbound;
    ob.insert(QStringLiteral("tag"), QStringLiteral("proxy"));

    QJsonObject inbound;
    inbound.insert(QStringLiteral("type"), QStringLiteral("socks"));
    inbound.insert(QStringLiteral("tag"), QStringLiteral("socks-in"));
    inbound.insert(QStringLiteral("listen"), QStringLiteral("127.0.0.1"));
    inbound.insert(QStringLiteral("listen_port"), socksPort);

    QJsonObject direct;
    direct.insert(QStringLiteral("type"), QStringLiteral("direct"));
    direct.insert(QStringLiteral("tag"), QStringLiteral("direct"));

    QJsonObject route;
    route.insert(QStringLiteral("final"), QStringLiteral("proxy"));

    QJsonObject cfg;
    QJsonObject log;
    log.insert(QStringLiteral("level"), QStringLiteral("warn"));
    cfg.insert(QStringLiteral("log"), log);
    cfg.insert(QStringLiteral("inbounds"), QJsonArray{inbound});
    cfg.insert(QStringLiteral("outbounds"), QJsonArray{ob, direct});
    cfg.insert(QStringLiteral("route"), route);
    return cfg;
}
