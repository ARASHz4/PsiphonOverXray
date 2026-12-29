pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

ThemedDialog {
    id: dlg
    title: qsTr("Add subscription")
    dialWidth: 540
    Text {
        text: qsTr("Subscription URL:")
        color: dlg.theme.textColor
    }
    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 38
        radius: 8
        color: dlg.theme.fieldBgColor
        border.color: dlg.theme.fieldBorderColor
        border.width: 1
        Text {
            visible: subUrlField.text === ""
            anchors.left: parent.left
            anchors.leftMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            text: "https://example.com/sub/..."
            color: dlg.theme.subTextColor
            font.pointSize: 13
        }
        TextInput {
            id: subUrlField
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            verticalAlignment: TextInput.AlignVCenter
            color: dlg.theme.textColor
            selectionColor: dlg.theme.accent
            selectedTextColor: dlg.theme.onAccentColor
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
