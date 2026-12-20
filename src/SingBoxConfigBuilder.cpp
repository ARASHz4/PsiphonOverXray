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

QJsonObject SingBoxConfigBuilder::buildTun(int enginePort, int psiphonPort, int apiPort,
                                           const QString &bindInterface)
{
    QJsonObject tun;
    tun.insert(QStringLiteral("type"), QStringLiteral("tun"));
    tun.insert(QStringLiteral("tag"), QStringLiteral("tun-in"));
    tun.insert(QStringLiteral("interface_name"), QStringLiteral("utun100"));
    // Non-template address: avoids colliding with other TUN clients on the
    // same machine that use the well-known 172.19.0.1/30 default.
    tun.insert(QStringLiteral("address"),
               QJsonArray{QStringLiteral("172.28.0.1/30"), QStringLiteral("fdfe:dcba:9876::1/126")});
    tun.insert(QStringLiteral("mtu"), 9000);
    tun.insert(QStringLiteral("auto_route"), true);
    tun.insert(QStringLiteral("strict_route"), false);
    tun.insert(QStringLiteral("stack"), QStringLiteral("system"));

    auto socksOutbound = [](const QString &tag, int port) {
        QJsonObject ob;
        ob.insert(QStringLiteral("type"), QStringLiteral("socks"));
        ob.insert(QStringLiteral("tag"), tag);
        ob.insert(QStringLiteral("server"), QStringLiteral("127.0.0.1"));
        ob.insert(QStringLiteral("server_port"), port);
        return ob;
    };
    QJsonObject selector;
    selector.insert(QStringLiteral("type"), QStringLiteral("selector"));
    selector.insert(QStringLiteral("tag"), QStringLiteral("proxy"));
    selector.insert(QStringLiteral("outbounds"), QJsonArray{QStringLiteral("engine"), QStringLiteral("psiphon")});
    selector.insert(QStringLiteral("default"), QStringLiteral("engine"));

    QJsonObject direct;
    direct.insert(QStringLiteral("type"), QStringLiteral("direct"));
    direct.insert(QStringLiteral("tag"), QStringLiteral("direct"));
    // Only the direct (LAN/private) egress is bound to the physical iface.
    // Do NOT use route.auto_detect_interface: it binds *every* outbound,
    // including the loopback SOCKS outbounds below, which then fails with
    // "can't assign requested address" dialing 127.0.0.1.
    if (!bindInterface.isEmpty())
        direct.insert(QStringLiteral("bind_interface"), bindInterface);

    QJsonObject privateRule;
    privateRule.insert(QStringLiteral("ip_is_private"), true);
    privateRule.insert(QStringLiteral("outbound"), QStringLiteral("direct"));

    QJsonObject route;
    route.insert(QStringLiteral("rules"), QJsonArray{privateRule});
    route.insert(QStringLiteral("final"), QStringLiteral("proxy"));

    QJsonObject tunApi;
    tunApi.insert(QStringLiteral("external_controller"), QStringLiteral("127.0.0.1:%1").arg(apiPort));
    QJsonObject experimental;
    experimental.insert(QStringLiteral("clash_api"), tunApi);

    QJsonObject cfg;
    QJsonObject log;
    log.insert(QStringLiteral("level"), QStringLiteral("warn"));
    cfg.insert(QStringLiteral("log"), log);
    cfg.insert(QStringLiteral("experimental"), experimental);
    cfg.insert(QStringLiteral("inbounds"), QJsonArray{tun});
    cfg.insert(QStringLiteral("outbounds"),
               QJsonArray{socksOutbound(QStringLiteral("engine"), enginePort),
                          socksOutbound(QStringLiteral("psiphon"), psiphonPort), selector, direct});
    cfg.insert(QStringLiteral("route"), route);
    return cfg;
}
