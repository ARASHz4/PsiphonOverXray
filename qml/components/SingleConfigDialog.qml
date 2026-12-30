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
    RowLayout {
        Layout.fillWidth: true
        spacing: 8
    TextArea {
        id: singleText
        Layout.fillWidth: true
        Layout.preferredHeight: 150
        placeholderText: "vless://..."
        placeholderTextColor: dlg.theme.subTextColor
        color: dlg.theme.textColor
        selectionColor: dlg.theme.accent
        selectedTextColor: dlg.theme.onAccentColor
        font.pointSize: 13
        wrapMode: TextArea.Wrap
        background: Rectangle {
            radius: 10
            color: dlg.theme.fieldBgColor
            border.color: dlg.theme.fieldBorderColor
            border.width: 1
        }
    }
        PButton { theme: dlg.theme
            text: qsTr("Paste")
            Layout.alignment: Qt.AlignTop
            onClicked: {
                const t = dlg.appController.clipboardText();
                if (t !== "") {
                    singleText.text = t;
                    singleText.cursorPosition = singleText.length;
                }
                singleText.forceActiveFocus();
            }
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
