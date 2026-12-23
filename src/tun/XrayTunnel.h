#pragma once

#include "TunnelEngine.h"

// Xray TUN pre-core engine: Xray's own TUN inbound owns utun100 and
// forwards to the engine SOCKS or the Psiphon SOCKS (chosen at config
// generation; Psiphon toggles restart it since Xray has no runtime
// selector switch we can call here). Scoped DNS points at the tunnel's
// hijack address like the sing-box pre-core.
class XrayTunnel : public TunnelEngine {
    Q_OBJECT

public:
    using TunnelEngine::TunnelEngine;

    bool start(bool psiphonActive) override;
    void stop() override;
    void applyScopedDns() override;
    // No runtime selector: inherited no-op applySelector; callers restart
    // via stop()+start() with the new psiphonActive choice (handled by
    // AppController::applyTunSelector like tun2proxy).
};
