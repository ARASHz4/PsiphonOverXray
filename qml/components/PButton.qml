pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

// Shared button primitive (after ps5upload's components/Button): four
// variants cover every in-app use, three sizes cover density:
//
//   variant "primary"   — main CTA; solid accent capsule.
//   variant "secondary" — neutral action (default); raised surface pill.
//   variant "ghost"     — tertiary/icon action; bare until hovered.
//   variant "danger"    — destructive; surface pill in red.
//
//   size "sm" — header/inline row actions (legacy default height 34).
//   size "md" — dialog confirms.
//   size "lg" — hero/full-width CTAs.
//
// The legacy `primary`/`danger` booleans still map onto the variant when
// `variant` is left empty, so existing call sites keep working unchanged.
Button {
    id: btn
    required property Theme theme
    property string variant: ""
    property string size: "md"
    // Named iconText: Button already owns an `icon` (pixmap) property.
    property string iconText: ""
    property bool primary: false
    property bool danger: false

    readonly property string effectiveVariant: btn.variant !== "" ? btn.variant
        : btn.danger ? "danger" : btn.primary ? "primary" : "secondary"
    readonly property bool isPrimary: effectiveVariant === "primary"
    readonly property bool isDanger: effectiveVariant === "danger"
    readonly property bool isGhost: effectiveVariant === "ghost"

    hoverEnabled: true
    // Size drives one shared height/font scale; explicit Layout heights win.
    implicitHeight: size === "lg" ? 42 : size === "sm" ? 30 : 34
    implicitWidth: contentItem.implicitWidth + 28
    opacity: btn.enabled ? 1.0 : 0.45

    background: Rectangle {
        // Capsule (ps5upload --radius-control): half the actual height,
        // so sm/md/lg all stay fully rounded without per-size radii.
        radius: height / 2
        color: btn.isDanger
               ? (btn.down ? btn.theme.dangerPressed : (btn.hovered ? btn.theme.dangerHover : btn.theme.danger))
               : btn.isPrimary
                 ? (btn.down ? btn.theme.accentPressed : (btn.hovered ? btn.theme.accentBright : btn.theme.accent))
                 : btn.isGhost
                   ? (btn.down ? btn.theme.buttonPressed : (btn.hovered ? btn.theme.hoverBg : "transparent"))
                   : (btn.down ? btn.theme.buttonPressed : (btn.hovered ? btn.theme.buttonHover : btn.theme.buttonNormal))
        Behavior on color { ColorAnimation { duration: 120 } }
        border.color: (btn.isPrimary || btn.isDanger || btn.isGhost) ? "transparent" : btn.theme.buttonBorder
        border.width: (btn.isPrimary || btn.isDanger || btn.isGhost) ? 0 : 1
    }
    contentItem: Text {
        text: btn.iconText !== "" ? btn.iconText + "  " + btn.text : btn.text
        color: (btn.isPrimary || btn.isDanger) ? btn.theme.onAccentColor : btn.theme.textColor
        font.pointSize: btn.size === "lg" ? 14 : btn.size === "sm" ? 12 : 13
        font.bold: btn.isPrimary
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
}
