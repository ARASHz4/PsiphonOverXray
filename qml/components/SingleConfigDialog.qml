pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ThemedDialog {
    id: dlg
    title: qsTr("Single config")
    dialWidth: 560
    Text {
        text: qsTr("URI link or Xray/sing-box JSON config:")
        color: dlg.theme.textColor
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }
    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 150
        radius: 10
        color: dlg.theme.fieldBgColor
        border.color: dlg.theme.fieldBorderColor
        border.width: 1
        Flickable {
            id: singleFlick
            anchors.fill: parent
            anchors.margins: 8
            clip: true
            contentWidth: width
            contentHeight: singleText.contentHeight
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 12 }
            TextEdit {
                id: singleText
                width: singleFlick.width
                height: Math.max(singleFlick.height, contentHeight)
                color: dlg.theme.textColor
                selectionColor: dlg.theme.accent
                selectedTextColor: dlg.theme.onAccentColor
                font.pointSize: 13
                wrapMode: TextEdit.Wrap
            }
        }
        Text {
            visible: singleText.text === ""
            anchors.left: parent.left
            anchors.leftMargin: 18
            anchors.top: parent.top
            anchors.topMargin: 16
            text: "vless://..."
            color: dlg.theme.subTextColor
            font.pointSize: 13
        }
    }
    RowLayout {
        Layout.alignment: Qt.AlignRight
        PButton { theme: dlg.theme
            text: qsTr("Cancel")
            onClicked: dlg.close()
        }
        PButton { theme: dlg.theme
            text: qsTr("Add")
            primary: true
            onClicked: {
                if (dlg.appController.addSingleConfigText(singleText.text)) {
                    singleText.text = ""
                    dlg.close()
                }
            }
        }
    }
}
