#pragma once

#include <QJsonObject>

// Builds a minimal Xray client config: local SOCKS inbound -> selected outbound.
// withStats enables the StatsService API inbound (traffic counters) used for
// the live session stats; only for the main engine, never the ping engine.
class XrayConfigBuilder {
public:
    // withForcedDns pins name resolution to a real resolver (1.1.1.1): needed
    // in tun2proxy TUN mode, whose virtual DNS hands out fake 198.18.x.x IPs
    // that a local engine must never try to dial after resolving its own
    // server hostname through the (tun2proxy-controlled) system resolver.
    static QJsonObject build(const QJsonObject &outbound, int socksPort, bool withStats = false,
                             bool withForcedDns = false);
};
