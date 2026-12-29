pragma ComponentBehavior: Bound

import QtQuick

// Typed theme tokens: every component declares `required property Theme
// theme` instead of an untyped `var`, so qmllint can check token names and
// types. One instance lives in main.qml, fed by the AppController's
// themeMode (system/light/dark) plus the OS palette.
QtObject {
    id: themeRoot
    required property var appController

    readonly property SystemPalette palette: SystemPalette {}

    readonly property bool darkMode: appController.themeMode === "dark" ? true
                                     : appController.themeMode === "light" ? false
                                     : palette.window.hslLightness < 0.5
    readonly property color bgColor: darkMode ? "#0b1220" : "#f3f5f9"
    readonly property color cardColor: darkMode ? "#111827" : "#ffffff"
    readonly property color cardBorder: darkMode ? "#1f2937" : "#e5e7eb"
    readonly property color textColor: darkMode ? "#e5e7eb" : "#111827"
    readonly property color subTextColor: darkMode ? "#9ca3af" : "#6b7280"
    readonly property color accent: "#2563eb"
    readonly property color accent2: "#06b6d4"
    readonly property color fieldBgColor: darkMode ? "#0b1220" : "#f9fafb"
    readonly property color fieldBorderColor: darkMode ? "#374151" : "#d1d5db"
    readonly property bool hasSelectedConfig: appController.configRows.some(function(r) { return r.selected; })
}
