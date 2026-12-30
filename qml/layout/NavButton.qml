pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import "../components"

// One sidebar navigation row: icon glyph + label, pill highlight when
// selected. In compact mode only the icon shows (narrow windows). The
// glyph is deliberately large (21pt) for legibility; the row height stays
// 40px so the tile size is unchanged.
Rectangle {
    id: navBtn
    required property Theme theme
    property string icon: ""
    property string label: ""
    property bool selected: false
    property bool compact: false
    signal clicked()

    Layout.fillWidth: true
    Layout.preferredHeight: 40
    radius: 10
    color: selected ? theme.navSelectedBg
           : (navMouse.containsMouse ? theme.hoverBg : "transparent")
    opacity: navBtn.enabled ? 1.0 : 0.45

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: navBtn.compact ? 0 : 12
        anchors.rightMargin: navBtn.compact ? 0 : 12
        spacing: 10
        Text {
            Layout.fillWidth: navBtn.compact
            horizontalAlignment: Text.AlignHCenter
            text: navBtn.icon
            color: navBtn.selected ? navBtn.theme.accent : navBtn.theme.subTextColor
            font.pointSize: 21
        }
        Text {
            visible: !navBtn.compact
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            text: navBtn.label
            color: navBtn.selected ? navBtn.theme.textColor : navBtn.theme.subTextColor
            font.pointSize: 13
            font.bold: navBtn.selected
            elide: Text.ElideRight
        }
    }
    MouseArea {
        id: navMouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: navBtn.clicked()
    }
}
