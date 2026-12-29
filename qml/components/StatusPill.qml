pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

Rectangle {
    id: pillRoot
    required property Theme theme
    property string text: ""
    property color dotColor: "#9ca3af"
    radius: 11
    implicitHeight: 34
    implicitWidth: pillRow.implicitWidth + 24
    color: theme.darkMode ? "#1f2937" : "#eef1f6"
    border.color: theme.cardBorder
    RowLayout {
        id: pillRow
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        spacing: 7
        Rectangle {
            Layout.preferredWidth: 9
            Layout.preferredHeight: 9
            radius: 4.5
            color: pillRoot.dotColor
            Layout.alignment: Qt.AlignVCenter
        }
        Text {
            text: pillRoot.text
            color: pillRoot.theme.textColor
            font.pointSize: 12
            font.bold: true
            Layout.alignment: Qt.AlignVCenter
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
        }
    }
}
