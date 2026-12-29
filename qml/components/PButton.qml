pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

// Themed button: a real Button control (Basic style, set in main.cpp)
// with theme-driven background/contentItem so its colors follow the app
// theme in light and dark mode on every platform.
Button {
    id: btn
    required property Theme theme
    property bool primary: false
    property bool danger: false

    hoverEnabled: true
    implicitHeight: 34
    implicitWidth: contentItem.implicitWidth + 28
    opacity: btn.enabled ? 1.0 : 0.45

    background: Rectangle {
        radius: 10
        color: btn.danger ? (btn.down ? btn.theme.dangerPressed : (btn.hovered ? btn.theme.dangerHover : btn.theme.danger))
             : btn.primary ? (btn.down ? btn.theme.accentPressed : (btn.hovered ? btn.theme.accentBright : btn.theme.accent))
             : (btn.down ? btn.theme.buttonPressed : (btn.hovered ? btn.theme.buttonHover : btn.theme.buttonNormal))
        gradient: (btn.primary && !btn.danger && !btn.down) ? (btn.hovered ? btnGradHover : btnGrad) : null
        Behavior on color { ColorAnimation { duration: 120 } }
        border.color: (btn.primary || btn.danger) ? "transparent" : btn.theme.buttonBorder
        border.width: (btn.primary || btn.danger) ? 0 : 1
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
    }
    contentItem: Text {
        text: btn.text
        color: (btn.primary || btn.danger) ? btn.theme.onAccentColor : btn.theme.textColor
        font.pointSize: 13
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
}
