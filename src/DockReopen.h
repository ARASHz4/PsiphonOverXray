#pragma once

#include <QObject>

class AppController;

// macOS: clicking the Dock icon while the window is hidden in the tray
// should reopen it. Qt exposes no reopen API, so this swizzles
// -[NSApplicationDelegate applicationShouldHandleReopen:hasVisibleWindows:]
// on Qt's delegate to also invoke AppController::dockReopen. No-op elsewhere.
class DockReopen {
public:
    static void install(AppController *target);
};
