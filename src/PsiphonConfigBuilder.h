#pragma once

#include <QJsonObject>
#include <QString>

// Builds a Psiphon tunnel-core config from the official PsiphonLinux template.
class PsiphonConfigBuilder {
public:
    static QJsonObject build(int regionIndex, int xraySocksPort, const QString &dataDir);
};
