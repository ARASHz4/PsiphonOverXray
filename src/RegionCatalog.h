#pragma once

#include <QString>

// All currently supported Psiphon egress regions (from the
// AvailableEgressRegions notice) with their flag emojis.
// Only one Psiphon instance runs at a time, so ports are fixed.
class RegionCatalog {
public:
    static int count();
    static QString codeAt(int index);
    static QString nameAt(int index); // English country name (translated at the call site)
    static QString flagAt(int index);
    static int indexOfCode(const QString &code);

    static constexpr int kPsiphonSocksPort = 1081;
    static constexpr int kPsiphonHttpPort = 8081;
    static constexpr int kXraySocksPort = 18080;
    static constexpr int kTunApiPort = 19090; // sing-box TUN pre-core control API (outbound selector)
    static constexpr int kXrayApiPort = 10085; // Xray StatsService API (dokodemo-door inbound)
};
