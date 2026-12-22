#pragma once

#include <QJsonObject>

// Builds a minimal Xray client config: local SOCKS inbound -> selected outbound.
// withStats enables the StatsService API inbound (traffic counters) used for
// the live session stats; only for the main engine, never the ping engine.
class XrayConfigBuilder {
public:
    static QJsonObject build(const QJsonObject &outbound, int socksPort, bool withStats = false);
};
