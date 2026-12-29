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
    color: btn.danger ? (btnMouse.pressed ? btn.theme.dangerPressed : (btnMouse.containsMouse ? btn.theme.dangerHover : btn.theme.danger))
         : btn.primary ? (btnMouse.pressed ? btn.theme.accentPressed : (btnMouse.containsMouse ? btn.theme.accentBright : btn.theme.accent))
         : (btnMouse.pressed ? btn.theme.buttonPressed : (btnMouse.containsMouse ? btn.theme.buttonHover : btn.theme.buttonNormal))
    gradient: (btn.primary && !btn.danger && !btnMouse.pressed) ? (btnMouse.containsMouse ? btnGradHover : btnGrad) : null
    Behavior on color { ColorAnimation { duration: 120 } }
    border.color: (btn.primary || btn.danger) ? "transparent" : btn.theme.buttonBorder
    border.width: (btn.primary || btn.danger) ? 0 : 1
    opacity: btn.enabled ? 1.0 : 0.45
    Gradient {
        id: btnGrad
        orientation: Gradient.Horizontal
        GradientStop { position: 0.0; color: btn.theme.accent }
        GradientStop { position: 1.0; color: btn.theme.accent2 }
    }
    Gradient {
        id: btnGradHover
        orientation: Gradient.Horizontal
        GradientStop { position: 0.0; color: btn.theme.accentBright }
        GradientStop { position: 1.0; color: btn.theme.accentCyanBright }
    }
    Text {
        id: btnLabel
        anchors.centerIn: parent
        width: Math.max(0, btn.width - 16)
        text: btn.text
        color: (btn.primary || btn.danger) ? btn.theme.onAccentColor : btn.theme.textColor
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
