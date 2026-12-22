#include "XrayConfigBuilder.h"

#include <QJsonArray>

#include "RegionCatalog.h"

QJsonObject XrayConfigBuilder::build(const QJsonObject &outbound, int socksPort, bool withStats)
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

    QJsonArray inbounds{socks};

    QJsonObject cfg;
    QJsonObject log;
    log.insert(QStringLiteral("loglevel"), QStringLiteral("warning"));
    cfg.insert(QStringLiteral("log"), log);

    if (withStats) {
        // StatsService counters (inbound>>>socks>>>traffic>>>uplink/downlink),
        // queried via `xray api statsquery`. The dokodemo-door inbound tagged
        // "api" plus the routing rule below is what Xray requires to serve
        // the gRPC API on that port (verified against the bundled binary).
        QJsonObject level;
        level.insert(QStringLiteral("statsInboundUplink"), true);
        level.insert(QStringLiteral("statsInboundDownlink"), true);
        level.insert(QStringLiteral("statsOutboundUplink"), true);
        level.insert(QStringLiteral("statsOutboundDownlink"), true);
        level.insert(QStringLiteral("statsUserUplink"), true);
        level.insert(QStringLiteral("statsUserDownlink"), true);
        QJsonObject system;
        system.insert(QStringLiteral("statsInboundUplink"), true);
        system.insert(QStringLiteral("statsInboundDownlink"), true);
        system.insert(QStringLiteral("statsOutboundUplink"), true);
        system.insert(QStringLiteral("statsOutboundDownlink"), true);
        QJsonObject policy;
        policy.insert(QStringLiteral("levels"), QJsonObject{{QStringLiteral("0"), level}});
        policy.insert(QStringLiteral("system"), system);
        cfg.insert(QStringLiteral("stats"), QJsonObject());
        cfg.insert(QStringLiteral("policy"), policy);

        QJsonObject api;
        api.insert(QStringLiteral("services"), QJsonArray{QStringLiteral("StatsService")});
        api.insert(QStringLiteral("tag"), QStringLiteral("api"));
        cfg.insert(QStringLiteral("api"), api);

        QJsonObject apiSettings;
        apiSettings.insert(QStringLiteral("address"), QStringLiteral("127.0.0.1"));
        QJsonObject apiInbound;
        apiInbound.insert(QStringLiteral("tag"), QStringLiteral("api"));
        apiInbound.insert(QStringLiteral("listen"), QStringLiteral("127.0.0.1"));
        apiInbound.insert(QStringLiteral("port"), RegionCatalog::kXrayApiPort);
        apiInbound.insert(QStringLiteral("protocol"), QStringLiteral("dokodemo-door"));
        apiInbound.insert(QStringLiteral("settings"), apiSettings);
        inbounds.append(apiInbound);

        QJsonObject rule;
        rule.insert(QStringLiteral("type"), QStringLiteral("field"));
        rule.insert(QStringLiteral("inboundTag"), QJsonArray{QStringLiteral("api")});
        rule.insert(QStringLiteral("outboundTag"), QStringLiteral("api"));
        QJsonObject routing;
        routing.insert(QStringLiteral("rules"), QJsonArray{rule});
        cfg.insert(QStringLiteral("routing"), routing);
    }

    cfg.insert(QStringLiteral("inbounds"), inbounds);
    cfg.insert(QStringLiteral("outbounds"), QJsonArray{outbound, direct});
    return cfg;
}
