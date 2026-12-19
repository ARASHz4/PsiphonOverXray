#pragma once

#include <QJsonObject>

// Builds a minimal Xray client config: local SOCKS inbound -> selected outbound.
class XrayConfigBuilder {
public:
    static QJsonObject build(const QJsonObject &outbound, int socksPort);
};
