pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ThemedDialog {
    id: dlg
    title: qsTr("Config")
    dialWidth: 560
    Text {
        text: qsTr("Config links or Xray/sing-box JSON (one or more):")
        color: dlg.theme.textColor
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 8
    // ScrollView so long pasted texts scroll (with a visible scrollbar)
    // instead of overflowing the fixed-height area.
    ScrollView {
        id: configScroll
        Layout.fillWidth: true
        Layout.preferredHeight: 170
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
        TextArea {
            id: configText
            width: configScroll.availableWidth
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
    }
        PButton { theme: dlg.theme
            text: qsTr("Paste")
            Layout.alignment: Qt.AlignTop
            onClicked: {
                const t = dlg.appController.clipboardText();
                if (t !== "") {
                    configText.text = t;
                    configText.cursorPosition = configText.length;
                }
                configText.forceActiveFocus();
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
                if (dlg.appController.addConfigsFromText(configText.text)) {
                    configText.text = ""
                    dlg.close()
                }
            }
        }
    }
}
