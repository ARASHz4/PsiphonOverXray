#include "SingBoxConfigBuilder.h"

#include <QJsonArray>

QJsonObject SingBoxConfigBuilder::build(const QJsonObject &outbound, int socksPort, bool withForcedDns)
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
    if (withForcedDns) {
        QJsonObject dnsServer;
        dnsServer.insert(QStringLiteral("type"), QStringLiteral("udp"));
        dnsServer.insert(QStringLiteral("server"), QStringLiteral("1.1.1.1"));
        QJsonObject dns;
        dns.insert(QStringLiteral("servers"), QJsonArray{dnsServer});
        cfg.insert(QStringLiteral("dns"), dns);
    }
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
    // dns_mode must stay disabled: sing-box 1.14's native/hijack modes
    // (with dns_address) break answers to the tunnel address and kill
    // resolution. The app points the Wi-Fi DNS at 172.28.0.2 itself while
    // TUN runs; scoped queries follow the utun connected route in and
    // are answered by the hijack-dns rule below (verified live).
    tun.insert(QStringLiteral("dns_mode"), QStringLiteral("disabled"));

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

    // DNS leak fix: hijack port-53 traffic (incl. queries to the LAN/ISP
    // resolver, which ip_is_private would otherwise send direct) and
    // resolve it here via DoH — the query then travels inside the tunnel
    // instead of leaking to the local provider's resolver.
    QJsonObject hijackRule;
    hijackRule.insert(QStringLiteral("port"), 53);
    hijackRule.insert(QStringLiteral("action"), QStringLiteral("hijack-dns"));

    QJsonObject doh;
    doh.insert(QStringLiteral("type"), QStringLiteral("https"));
    doh.insert(QStringLiteral("tag"), QStringLiteral("doh"));
    doh.insert(QStringLiteral("server"), QStringLiteral("1.1.1.1"));
    doh.insert(QStringLiteral("path"), QStringLiteral("/dns-query"));
    doh.insert(QStringLiteral("detour"), QStringLiteral("proxy"));
    QJsonObject localDns;
    localDns.insert(QStringLiteral("type"), QStringLiteral("local"));
    localDns.insert(QStringLiteral("tag"), QStringLiteral("local"));
    QJsonObject localRule;
    localRule.insert(QStringLiteral("domain_suffix"), QJsonArray{QStringLiteral(".local")});
    localRule.insert(QStringLiteral("server"), QStringLiteral("local"));
    QJsonObject dns;
    dns.insert(QStringLiteral("servers"), QJsonArray{doh, localDns});
    dns.insert(QStringLiteral("rules"), QJsonArray{localRule});
    dns.insert(QStringLiteral("final"), QStringLiteral("doh"));

    QJsonObject route;
    route.insert(QStringLiteral("rules"), QJsonArray{hijackRule, privateRule});
    route.insert(QStringLiteral("final"), QStringLiteral("proxy"));
    route.insert(QStringLiteral("default_domain_resolver"), QStringLiteral("local"));

    QJsonObject tunApi;
    tunApi.insert(QStringLiteral("external_controller"), QStringLiteral("127.0.0.1:%1").arg(apiPort));
    QJsonObject experimental;
    experimental.insert(QStringLiteral("clash_api"), tunApi);

    QJsonObject cfg;
    QJsonObject log;
    log.insert(QStringLiteral("level"), QStringLiteral("warn"));
    cfg.insert(QStringLiteral("log"), log);
    cfg.insert(QStringLiteral("dns"), dns);
    cfg.insert(QStringLiteral("experimental"), experimental);
    cfg.insert(QStringLiteral("inbounds"), QJsonArray{tun});
    cfg.insert(QStringLiteral("outbounds"),
               QJsonArray{socksOutbound(QStringLiteral("engine"), enginePort),
                          socksOutbound(QStringLiteral("psiphon"), psiphonPort), selector, direct});
    cfg.insert(QStringLiteral("route"), route);
    return cfg;
}
