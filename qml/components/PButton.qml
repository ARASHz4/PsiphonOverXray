pragma ComponentBehavior: Bound

import QtQuick

// Custom button built from plain items (not a styled Button): the
// OS-default native style ignores Button background/contentItem
// customization and its button face camouflages against our light
// cards. Colors/states are therefore drawn here explicitly so the
// button stays visible and readable in both light and dark mode.
Rectangle {
    id: btn
    required property Theme theme
    property bool primary: false
    property bool danger: false
    property string text: ""
    property font font: btnLabel.font
    signal clicked()
    implicitHeight: 34
    implicitWidth: btnLabel.implicitWidth + 28
    radius: 10 // Rectangle's own radius; instances may override (e.g. 14)
    color: btn.danger ? (btnMouse.pressed ? "#991b1b" : (btnMouse.containsMouse ? "#ef4444" : "#dc2626"))
         : btn.primary ? (btnMouse.pressed ? "#1d4ed8" : (btnMouse.containsMouse ? "#3b82f6" : "#2563eb"))
         : (btnMouse.pressed ? pressedColor : (btnMouse.containsMouse ? hoverColor : normalColor))
    gradient: (btn.primary && !btn.danger && !btnMouse.pressed) ? (btnMouse.containsMouse ? btnGradHover : btnGrad) : null
    Behavior on color { ColorAnimation { duration: 120 } }
    border.color: (btn.primary || btn.danger) ? "transparent" : borderColor
    border.width: (btn.primary || btn.danger) ? 0 : 1
    opacity: btn.enabled ? 1.0 : 0.45
    property color hoverColor: theme.darkMode ? "#374151" : "#e5e7eb"
    property color normalColor: theme.darkMode ? "#1f2937" : "#ffffff"
    property color pressedColor: theme.darkMode ? "#4b5563" : "#d1d5db"
    property color borderColor: theme.darkMode ? "#6b7280" : "#9ca3af"
    Gradient {
        id: btnGrad
        orientation: Gradient.Horizontal
        GradientStop { position: 0.0; color: "#2563eb" }
        GradientStop { position: 1.0; color: "#06b6d4" }
    }
    Gradient {
        id: btnGradHover
        orientation: Gradient.Horizontal
        GradientStop { position: 0.0; color: "#3b82f6" }
        GradientStop { position: 1.0; color: "#22d3ee" }
    }
    Text {
        id: btnLabel
        anchors.centerIn: parent
        width: Math.max(0, btn.width - 16)
        text: btn.text
        color: (btn.primary || btn.danger) ? "white" : btn.theme.textColor
        font.pointSize: 13
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    MouseArea {
        id: btnMouse
        anchors.fill: parent
        hoverEnabled: true
        enabled: btn.enabled
        cursorShape: Qt.PointingHandCursor
        onClicked: btn.clicked()
    }
}
