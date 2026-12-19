#pragma once

#include <QJsonObject>

// Builds a minimal sing-box client config: local SOCKS inbound -> selected outbound.
class SingBoxConfigBuilder {
public:
    static QJsonObject build(const QJsonObject &outbound, int socksPort);
};
