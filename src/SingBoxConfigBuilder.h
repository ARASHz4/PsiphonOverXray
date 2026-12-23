#pragma once

#include <QJsonObject>

// Builds a minimal sing-box client config: local SOCKS inbound -> selected outbound.
class SingBoxConfigBuilder {
public:
    // withForcedDns pins resolution to 1.1.1.1 (tun2proxy mode; see
    // XrayConfigBuilder::build).
    static QJsonObject build(const QJsonObject &outbound, int socksPort, bool withForcedDns = false);
    // TUN pre-core (second sing-box): utun inbound -> selector(engine SOCKS | Psiphon SOCKS).
    // The selector is switched at runtime via the control API, so toggling Psiphon
    // never requires restarting (or re-elevating) this root process.
    static QJsonObject buildTun(int enginePort, int psiphonPort, int apiPort,
                                const QString &bindInterface = QString());
};
