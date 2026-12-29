pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Theme-colored modal dialog built on the Dialog control (Basic style):
// modal dimming, Escape handling and popup anchoring come from Popup;
// the card surface and title row are themed explicitly. Content passed
// by subclasses lands in the inner column via the default alias.
// Scrim clicks do not dismiss (only explicit buttons / Escape), matching
// the previous custom overlay behavior.
Dialog {
    id: dlgRoot
    required property Theme theme
    required property var appController
    property int dialWidth: 520

    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(dialWidth, Overlay.overlay ? Overlay.overlay.width * 0.9 : dialWidth)
    padding: 16
    closePolicy: Popup.CloseOnEscape
    background: Rectangle {
        radius: 16
        color: dlgRoot.theme.cardColor
        border.color: dlgRoot.theme.cardBorder
        border.width: 1
    }
    contentItem: ColumnLayout {
        id: dlgColumn
        spacing: 12
        LayoutMirroring.enabled: dlgRoot.appController.language === "fa"
        LayoutMirroring.childrenInherit: true
        Text {
            visible: dlgRoot.title !== ""
            text: dlgRoot.title
            color: dlgRoot.theme.textColor
            font.pointSize: 16
            font.bold: true
        }
    }
    default property alias extraContent: dlgColumn.data
}
