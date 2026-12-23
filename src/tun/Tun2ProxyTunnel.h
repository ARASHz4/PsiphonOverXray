#pragma once

#include "TunnelEngine.h"

// tun2proxy TUN engine: userspace TCP/IP stack forwarding to a local
// SOCKS proxy (engine or Psiphon port; restarted on Psiphon toggles since
// it has no runtime selector). On macOS it is launched WITHOUT --setup
// and the app manages routes itself (see MacTunBackend), so system DNS
// is never touched in this mode.
class Tun2ProxyTunnel : public TunnelEngine {
    Q_OBJECT

public:
    using TunnelEngine::TunnelEngine;

    bool start(bool psiphonActive) override;
    void stop() override;
    // DNS capture via backend host routes to the virtual DNS (no system
    // DNS setting is changed); no selector (restart instead).
    void applyScopedDns() override;
};
