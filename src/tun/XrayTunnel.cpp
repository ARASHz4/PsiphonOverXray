#include "XrayTunnel.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "ProcessManager.h"
#include "RegionCatalog.h"
#include "TunBackend.h"

namespace {
QJsonObject buildXrayTunConfig(bool psiphonActive, const QString &bindInterface)
{
    QJsonObject tun;
    tun.insert(QStringLiteral("name"), QStringLiteral("utun100"));
    tun.insert(QStringLiteral("mtu"), 1500);
    tun.insert(QStringLiteral("gateway"),
               QJsonArray{QStringLiteral("172.28.0.1/30"), QStringLiteral("fdfe:dcba:9876::1/126")});
    tun.insert(QStringLiteral("dns"), QJsonArray{QStringLiteral("172.28.0.2")});
    // Capture IPv6 too (like the sing-box pre-core): with only 0.0.0.0/0,
    // v6 traffic exits via en0 and IP/DNS checks that prefer v6 show the
    // real address even though v4 is fully tunnelled.
    tun.insert(QStringLiteral("autoSystemRoutingTable"),
               QJsonArray{QStringLiteral("0.0.0.0/0"), QStringLiteral("::/0")});
    tun.insert(QStringLiteral("autoOutboundConnection"), true);

    QJsonObject sniffing;
    sniffing.insert(QStringLiteral("enabled"), true);
    sniffing.insert(QStringLiteral("destOverride"),
                    QJsonArray{QStringLiteral("http"), QStringLiteral("tls")});

    QJsonObject inbound;
    inbound.insert(QStringLiteral("tag"), QStringLiteral("tun-in"));
    inbound.insert(QStringLiteral("protocol"), QStringLiteral("tun"));
    inbound.insert(QStringLiteral("settings"), tun);
    inbound.insert(QStringLiteral("sniffing"), sniffing);

    auto socksOutbound = [](const QString &tag, int port) {
        QJsonObject ob;
        ob.insert(QStringLiteral("tag"), tag);
        ob.insert(QStringLiteral("protocol"), QStringLiteral("socks"));
        QJsonObject settings;
        settings.insert(QStringLiteral("address"), QStringLiteral("127.0.0.1"));
        settings.insert(QStringLiteral("port"), port);
        ob.insert(QStringLiteral("settings"), settings);
        return ob;
    };

    QJsonObject direct;
    direct.insert(QStringLiteral("tag"), QStringLiteral("direct"));
    direct.insert(QStringLiteral("protocol"), QStringLiteral("freedom"));
    if (!bindInterface.isEmpty()) {
        QJsonObject sockopt;
        sockopt.insert(QStringLiteral("interface"), bindInterface);
        QJsonObject ss;
        ss.insert(QStringLiteral("sockopt"), sockopt);
        direct.insert(QStringLiteral("streamSettings"), ss);
    }

    // Private/LAN ranges go direct (explicit CIDRs: Xray 26.12 needs a
    // geoip.dat file for geoip:private, which is not shipped).
    const QJsonArray privateRanges{
        QStringLiteral("10.0.0.0/8"), QStringLiteral("172.16.0.0/12"),
        QStringLiteral("192.168.0.0/16"), QStringLiteral("127.0.0.0/8"),
        QStringLiteral("169.254.0.0/16"), QStringLiteral("::1/128"),
        QStringLiteral("fc00::/8"), QStringLiteral("fe80::/10")};
    QJsonObject privateRule;
    privateRule.insert(QStringLiteral("type"), QStringLiteral("field"));
    privateRule.insert(QStringLiteral("ip"), privateRanges);
    privateRule.insert(QStringLiteral("outboundTag"), QStringLiteral("direct"));
    QJsonObject finalRule;
    finalRule.insert(QStringLiteral("type"), QStringLiteral("field"));
    finalRule.insert(QStringLiteral("network"), QStringLiteral("tcp,udp"));
    finalRule.insert(QStringLiteral("outboundTag"),
                     psiphonActive ? QStringLiteral("psiphon") : QStringLiteral("engine"));

    // DNS queries entering the tunnel are answered by Xray's built-in DNS
    // outbound (real resolver 1.1.1.1) instead of being forwarded to the
    // LAN resolver — this is what prevents DNS leaks without touching any
    // system DNS setting. The rule must precede the private-range direct
    // rule (the LAN resolver IP is private).
    QJsonObject dnsOut;
    dnsOut.insert(QStringLiteral("tag"), QStringLiteral("dns-out"));
    dnsOut.insert(QStringLiteral("protocol"), QStringLiteral("dns"));
    QJsonObject dnsSettings;
    dnsSettings.insert(QStringLiteral("address"), QStringLiteral("1.1.1.1"));
    dnsSettings.insert(QStringLiteral("port"), 53);
    dnsOut.insert(QStringLiteral("settings"), dnsSettings);
    // The dns outbound's own upstream queries must egress via the physical
    // interface, not re-enter this tunnel (which loops them back into
    // dns-out forever and starves resolution). Two belt-and-braces hooks:
    // sockopt bind here, plus the inboundTag "dns" routing rule below.
    if (!bindInterface.isEmpty()) {
        QJsonObject sockopt;
        sockopt.insert(QStringLiteral("interface"), bindInterface);
        QJsonObject ss;
        ss.insert(QStringLiteral("sockopt"), sockopt);
        dnsOut.insert(QStringLiteral("streamSettings"), ss);
    }
    QJsonObject dnsInboundRule;
    dnsInboundRule.insert(QStringLiteral("type"), QStringLiteral("field"));
    dnsInboundRule.insert(QStringLiteral("inboundTag"), QJsonArray{QStringLiteral("dns")});
    // Upstream DNS queries go through the proxy outbound (not direct):
    // a direct egress from Xray itself is visible to the LAN/ISP and can
    // loop back into this tunnel. The engine server IP is pinned at
    // config-build time, so detouring DNS through the proxy cannot
    // deadlock on resolving the proxy's own hostname.
    dnsInboundRule.insert(QStringLiteral("outboundTag"),
                          psiphonActive ? QStringLiteral("psiphon") : QStringLiteral("engine"));
    QJsonObject dnsRule;
    dnsRule.insert(QStringLiteral("type"), QStringLiteral("field"));
    dnsRule.insert(QStringLiteral("port"), QStringLiteral("53"));
    dnsRule.insert(QStringLiteral("network"), QStringLiteral("tcp,udp"));
    dnsRule.insert(QStringLiteral("outboundTag"), QStringLiteral("dns-out"));

    QJsonObject cfg;
    QJsonObject log;
    log.insert(QStringLiteral("loglevel"), QStringLiteral("warning"));
    cfg.insert(QStringLiteral("log"), log);
    cfg.insert(QStringLiteral("inbounds"), QJsonArray{inbound});
    cfg.insert(QStringLiteral("outbounds"),
               QJsonArray{socksOutbound(QStringLiteral("engine"), RegionCatalog::kXraySocksPort),
                          socksOutbound(QStringLiteral("psiphon"), RegionCatalog::kPsiphonSocksPort),
                          dnsOut, direct});
    QJsonObject routing;
    routing.insert(QStringLiteral("rules"), QJsonArray{dnsInboundRule, dnsRule, privateRule, finalRule});
    cfg.insert(QStringLiteral("routing"), routing);
    return cfg;
}
} // namespace

bool XrayTunnel::start(bool psiphonActive)
{
    const QString bin = m_proc->findBinary(QStringLiteral("xray"));
    if (bin.isEmpty()) {
        logLine(trTun("xray binary not found for TUN."));
        return false;
    }
    if (checkForeignConflict())
        return false;

    const QString cfgPath = m_supportDir + QStringLiteral("/tun-xray-pre-config.json");
    const QJsonObject cfg = buildXrayTunConfig(
        psiphonActive, m_backend ? m_backend->defaultInterfaceName() : QString());
    QFile f(cfgPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        logLine(trTun("Cannot write TUN config."));
        return false;
    }
    f.write(QJsonDocument(cfg).toJson(QJsonDocument::Indented));
    f.close();

    logLine(trTun("Starting TUN core — administrator approval required..."));
    QString sudoErr;
    bool helperPrompted = false;
    if (m_proc->ensureTunSudoers(bin, sudoErr, &helperPrompted))
        logLine(trTun("Password-less TUN helper is ready."));
    else
        logLine(trTun("TUN helper setup failed (%1); continuing with per-launch prompt.").arg(sudoErr));
    QString err;
    // The platform backends launch `<binary> run -c <config>` for the TUN
    // pre-core, which is exactly Xray's CLI shape too.
    if (!m_proc->startTun(bin, cfgPath, m_supportDir + QStringLiteral("/tun-core.log"), err, !helperPrompted)) {
        logLine(trTun("TUN failed to start: %1").arg(err));
        return false;
    }
    writePidFile();
    logLine(trTun("TUN mode on — all system traffic is tunnelled."));
    applyScopedDns();
    return true;
}

void XrayTunnel::stop()
{
    m_proc->stopTun();
    QFile::remove(m_supportDir + QStringLiteral("/tun.pid"));
    if (m_backend)
        m_backend->removeInterfaceDns();
}

void XrayTunnel::applyScopedDns()
{
    if (!m_backend)
        return;
#if defined(Q_OS_WIN)
    // Windows: never point the interface DNS at the Xray TUN address —
    // queries to it are not answered there (see WindowsTunBackend::
    // startTun). Resolver queries to the LAN DNS server are captured by
    // the port-53 -> dns-out rule in the TUN config instead.
    return;
#endif
    // Same hijack-address scheme as the sing-box pre-core: the Xray TUN
    // gateway is 172.28.0.1/30 with DNS at 172.28.0.2 (config above), and
    // port-53 traffic is routed onward to the engine like everything else.
    m_backend->setDnsServerAddress(QStringLiteral("172.28.0.2"));
    m_backend->applyScopedDns();
}
