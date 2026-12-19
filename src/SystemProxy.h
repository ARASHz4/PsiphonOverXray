#pragma once

#include <QString>

// macOS system SOCKS proxy via networksetup (admin prompt through osascript).
// No Network Extension / Developer account required. No-op error on other OSes.
class SystemProxy {
public:
    static bool apply(int socksPort, QString &error);
    static bool remove(QString &error);
};
