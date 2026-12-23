#pragma once

#include "TunnelEngine.h"

// sing-box TUN pre-core engine: privileged sing-box owning utun100 with an
// outbound selector (engine | psiphon) switched at runtime via its
// control API, plus scoped DNS pointing at its hijack address.
class SingBoxTunnel : public TunnelEngine {
    Q_OBJECT

public:
    using TunnelEngine::TunnelEngine;

    bool start(bool psiphonActive) override;
    void stop() override;
    void applySelector(bool psiphonActive) override;
    void applyScopedDns() override;
};
