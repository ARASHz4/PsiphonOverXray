#include "DockReopen.h"

#if defined(Q_OS_MACOS)
#include <objc/runtime.h>

#include <QMetaObject>

#include "AppController.h"

// objc_msgSend is unusable from plain C++ (declared with no prototype);
// declare the variadic form ourselves.
extern "C" id objc_msgSend(id receiver, SEL selector, ...);

namespace {
AppController *g_dockReopenTarget = nullptr;
IMP g_originalReopen = nullptr;

BOOL dockReopenImp(id self, SEL cmd, id sender, BOOL hasVisibleWindows)
{
    if (g_originalReopen) {
        auto orig = reinterpret_cast<BOOL (*)(id, SEL, id, BOOL)>(g_originalReopen);
        orig(self, cmd, sender, hasVisibleWindows);
    }
    if (g_dockReopenTarget)
        QMetaObject::invokeMethod(g_dockReopenTarget, "dockReopen", Qt::QueuedConnection);
    return YES;
}
} // namespace

void DockReopen::install(AppController *target)
{
    g_dockReopenTarget = target;
    id app = objc_msgSend(reinterpret_cast<id>(objc_getClass("NSApplication")), sel_registerName("sharedApplication"));
    if (!app)
        return;
    id delegate = objc_msgSend(app, sel_registerName("delegate"));
    if (!delegate)
        return;
    SEL sel = sel_registerName("applicationShouldHandleReopen:hasVisibleWindows:");
    Class cls = object_getClass(delegate);
    // Qt's delegate does not implement this selector (AppKit only sends
    // reopen to delegates that respond to it), so add the method to its
    // class; if a given Qt version does implement it, exchange instead.
    if (class_addMethod(cls, sel, reinterpret_cast<IMP>(&dockReopenImp), "B@:@B"))
        return;
    Method method = class_getInstanceMethod(cls, sel);
    if (!method)
        return;
    g_originalReopen = method_getImplementation(method);
    method_setImplementation(method, reinterpret_cast<IMP>(&dockReopenImp));
}
#else
#include "AppController.h"

void DockReopen::install(AppController *target)
{
    Q_UNUSED(target);
}
#endif
