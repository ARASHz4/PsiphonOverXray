pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import "../components"
import "../pages"

// App shell (after ps5upload's layout/AppShell + react-router routes +
// KeptScreens): a persistent sidebar on the start side and a StackLayout
// as the route table. Switching routes only changes currentIndex — every
// screen stays instantiated (kept alive), so list scroll, trip state and
// half-typed dialogs survive navigation exactly like the web original.
//
// Route table: 0 = home (MainPage), 1 = Psiphon country, 2 = log,
// 3 = settings, 4 = about.
// Pages ask to move with signals instead of toggling `visible` overlays.
Item {
    id: shell
    required property Theme theme
    required property var appController
    property int currentRoute: 0

    function go(route) {
        shell.currentRoute = route;
    }

    // Standard Qt RTL recipe, on the content root (a Window is not an
    // Item and does not propagate mirroring to its content tree).
    LayoutMirroring.enabled: shell.appController !== null
                             && shell.appController.language === "fa"
    LayoutMirroring.childrenInherit: true

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Sidebar {
            theme: shell.theme
            appController: shell.appController
            compact: shell.width < 640
            currentIndex: shell.currentRoute
            onNavigated: (index) => shell.go(index)
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: shell.currentRoute

            MainPage {
                theme: shell.theme
                appController: shell.appController
                onOpenPsiphonRequested: shell.go(1)
                onOpenLogRequested: shell.go(2)
            }

            // No per-page Back buttons: the persistent sidebar (always
            // visible) is the way back to Home from every route.
            PsiphonPage {
                theme: shell.theme
                appController: shell.appController
            }

            LogPage {
                theme: shell.theme
                appController: shell.appController
            }

            SettingsPage {
                theme: shell.theme
                appController: shell.appController
            }

            AboutPage {
                theme: shell.theme
                appController: shell.appController
            }
        }
    }
}
