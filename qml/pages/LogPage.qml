pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

// Log page: separate full-window page (opened from the Log button).
Item {
    id: logPage
    required property Theme theme
    required property var appController
    signal backRequested()
    anchors.fill: parent
    visible: false
    z: 20
    LayoutMirroring.enabled: logPage.appController.language === "fa"
    LayoutMirroring.childrenInherit: true
    Rectangle {
        anchors.fill: parent
        color: logPage.theme.bgColor
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 18
        spacing: 14
        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            PButton { theme: logPage.theme
                text: "‹ " + qsTr("Back")
                onClicked: logPage.backRequested()
            }
            Text {
                text: qsTr("Log")
                color: logPage.theme.textColor
                font.pointSize: 18
                font.bold: true
            }
            Item { Layout.fillWidth: true }
            PButton { theme: logPage.theme
                text: qsTr("Clear")
                onClicked: logPage.appController.clearLog()
            }
        }
    // Log
    Card { theme: logPage.theme
        Layout.fillWidth: true
        Layout.fillHeight: true
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 14
            spacing: 8
            Text {
                text: qsTr("Log")
                color: logPage.theme.textColor
                font.pointSize: 14
                font.bold: true
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: 10
                color: logPage.theme.fieldBgColor
                border.color: logPage.theme.fieldBorderColor
                border.width: 1
                Flickable {
                    id: logFlick
                    anchors.fill: parent
                    anchors.margins: 8
                    clip: true
                    contentWidth: width
                    contentHeight: logEdit.contentHeight
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 12 }
                    TextEdit {
                        id: logEdit
                        width: logFlick.width
                        height: Math.max(logFlick.height, contentHeight)
                        readOnly: true
                        text: logPage.appController.logText
                        color: logPage.theme.textColor
                        selectionColor: logPage.theme.accent
                        selectedTextColor: logPage.theme.onAccentColor
                        font.family: "Menlo"
                        font.pointSize: 12
                        wrapMode: TextEdit.Wrap
                        onTextChanged: {
                            cursorPosition = length
                            logFlick.contentY = Math.max(0, logFlick.contentHeight - logFlick.height)
                        }
                    }
                }
            }
        }
    }
    }
}
