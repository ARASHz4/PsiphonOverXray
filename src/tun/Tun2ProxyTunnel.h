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
    // No scoped DNS and no selector for tun2proxy (both intentionally
    // inherited no-ops from TunnelEngine).
};
