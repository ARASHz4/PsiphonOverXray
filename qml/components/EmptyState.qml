pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

// Empty-state block (after ps5upload's components/EmptyState): centered
// icon, title and message with one optional action, shown in place of a
// list/model when there is nothing to show yet.
Item {
    id: emptyRoot
    required property Theme theme
    property string icon: ""
    property string title: ""
    property string message: ""
    property string actionText: ""
    signal actionClicked()

    implicitWidth: emptyColumn.implicitWidth
    implicitHeight: emptyColumn.implicitHeight

    ColumnLayout {
        id: emptyColumn
        anchors.centerIn: parent
        spacing: 6
        width: Math.min(emptyRoot.width, 420)

        Text {
            visible: emptyRoot.icon !== ""
            Layout.alignment: Qt.AlignHCenter
            text: emptyRoot.icon
            color: emptyRoot.theme.subTextColor
            font.pointSize: 28
        }
        Text {
            visible: emptyRoot.title !== ""
            Layout.alignment: Qt.AlignHCenter
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: emptyRoot.title
            color: emptyRoot.theme.textColor
            font.pointSize: 14
            font.bold: true
        }
        Text {
            visible: emptyRoot.message !== ""
            Layout.alignment: Qt.AlignHCenter
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: emptyRoot.message
            color: emptyRoot.theme.subTextColor
            font.pointSize: 12
        }
        PButton {
            visible: emptyRoot.actionText !== ""
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 6
            theme: emptyRoot.theme
            variant: "primary"
            size: "lg"
            text: emptyRoot.actionText
            onClicked: emptyRoot.actionClicked()
        }
    }
}
