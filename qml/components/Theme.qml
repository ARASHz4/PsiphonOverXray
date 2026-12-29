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
    // "Sense" shell palette (after ps5upload's design system): a calm
    // neutral window, cards one step lighter, one system-blue accent.
    // Components reference tokens only — switching theme redefines them
    // here and nowhere else.
    readonly property color bgColor: darkMode ? "#1e1e20" : "#f5f5f7"
    readonly property color cardColor: darkMode ? "#2a2a2d" : "#ffffff"
    readonly property color cardBorder: darkMode ? "#3a3a3e" : "#e3e3e6"
    readonly property color sidebarBg: darkMode ? "#232325" : "#ececf0"
    readonly property color textColor: darkMode ? "#f5f5f7" : "#1d1d1f"
    readonly property color subTextColor: darkMode ? "#a1a1a8" : "#6e6e76"
    readonly property color accent: "#0a84ff"
    readonly property color accent2: "#06b6d4"

    // Concentric radius scale (shell): capsule controls, field, card, panel.
    readonly property int radiusControl: 999
    readonly property int radiusField: 8
    readonly property int radiusCard: 14
    readonly property int radiusPanel: 16
    // Shared spacing rhythm for shell rows/columns.
    readonly property int spaceXs: 4
    readonly property int spaceSm: 8
    readonly property int spaceMd: 12
    readonly property int spaceLg: 16
    readonly property int spaceXl: 24
    readonly property color fieldBgColor: darkMode ? "#0b1220" : "#f9fafb"
    readonly property color fieldBorderColor: darkMode ? "#374151" : "#d1d5db"
    readonly property bool hasSelectedConfig: appController.configRows.some(function(r) { return r.selected; })

    // Semantic colors formerly hardcoded across the UI.
    readonly property color onAccentColor: "#ffffff"
    readonly property color success: "#16a34a"
    readonly property color successBright: "#22c55e"
    readonly property color accentBright: "#3b82f6"
    readonly property color accentCyanBright: "#22d3ee"
    readonly property color accentPressed: "#1d4ed8"
    readonly property color danger: "#dc2626"
    readonly property color dangerHover: "#ef4444"
    readonly property color dangerPressed: "#991b1b"
    readonly property color scrim: "#000000"
    readonly property color selectedBg: darkMode ? "#1e3a5f" : "#dbeafe"
    readonly property color navSelectedBg: darkMode ? "#3a3a3e" : "#ffffff"
    readonly property color hoverBg: darkMode ? "#343438" : "#e9e9ee"
    readonly property color pillBg: darkMode ? "#343438" : "#eef1f6"
    readonly property color powerOffBg: darkMode ? "#1f2937" : "#ffffff"
    readonly property color switchOff: darkMode ? "#374151" : "#d1d5db"
    readonly property color switchOffHover: darkMode ? "#4b5563" : "#9ca3af"
    readonly property color buttonNormal: darkMode ? "#1f2937" : "#ffffff"
    readonly property color buttonHover: darkMode ? "#374151" : "#e5e7eb"
    readonly property color buttonPressed: darkMode ? "#4b5563" : "#d1d5db"
    readonly property color buttonBorder: darkMode ? "#6b7280" : "#9ca3af"
}
