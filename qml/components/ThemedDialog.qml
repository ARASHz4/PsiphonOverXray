pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

// Theme-colored modal dialog (custom overlay card). The native Dialog
// control takes its surface colors from the OS style and ignores our
// light/dark theme, so dialogs are plain items using window colors.
Item {
    id: dlgRoot
    required property Theme theme
    required property var appController
    property string title: ""
    property int dialWidth: 520
    function open() { visible = true }
    function close() { visible = false }
    anchors.fill: parent
    visible: false
    z: 30
    LayoutMirroring.enabled: dlgRoot.appController.language === "fa"
    LayoutMirroring.childrenInherit: true
    Rectangle {
        anchors.fill: parent
        color: dlgRoot.theme.scrim
        opacity: 0.35
        MouseArea {
            anchors.fill: parent
            onClicked: dlgRoot.close()
        }
    }
    Rectangle {
        anchors.centerIn: parent
        width: Math.min(dlgRoot.dialWidth, dlgRoot.width * 0.9)
        height: dlgColumn.implicitHeight + 32
        radius: 16
        color: dlgRoot.theme.cardColor
        border.color: dlgRoot.theme.cardBorder
        border.width: 1
        MouseArea { anchors.fill: parent; onClicked: {} } // block scrim clicks through the card
        ColumnLayout {
            id: dlgColumn
            anchors.fill: parent
            anchors.margins: 16
            spacing: 12
            Text {
                visible: dlgRoot.title !== ""
                text: dlgRoot.title
                color: dlgRoot.theme.textColor
                font.pointSize: 16
                font.bold: true
            }
        }
    }
    default property alias contentData: dlgColumn.data
}
