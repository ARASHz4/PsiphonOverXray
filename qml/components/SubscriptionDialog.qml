pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ThemedDialog {
    id: dlg
    title: qsTr("Add subscription")
    dialWidth: 540
    Text {
        text: qsTr("Subscription URL:")
        color: dlg.theme.textColor
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 8
    TextField {
        id: subUrlField
        Layout.fillWidth: true
        Layout.preferredHeight: 38
        placeholderText: "https://example.com/sub/..."
        placeholderTextColor: dlg.theme.subTextColor
        color: dlg.theme.textColor
        selectionColor: dlg.theme.accent
        selectedTextColor: dlg.theme.onAccentColor
        selectByMouse: true
        font.pointSize: 13
        background: Rectangle {
            radius: 8
            color: dlg.theme.fieldBgColor
            border.color: dlg.theme.fieldBorderColor
            border.width: 1
        }
    }
        PButton { theme: dlg.theme
            text: qsTr("Paste")
            Layout.preferredHeight: 38
            onClicked: {
                const t = dlg.appController.clipboardText().trim();
                if (t !== "") {
                    subUrlField.text = t;
                    subUrlField.cursorPosition = subUrlField.length;
                }
                subUrlField.forceActiveFocus();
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
            text: qsTr("Fetch & add")
            primary: true
            onClicked: {
                if (subUrlField.text.trim() !== "") {
                    dlg.appController.fetchSubscriptionUrl(subUrlField.text.trim())
                    dlg.close()
                }
            }
        }
    }
}
