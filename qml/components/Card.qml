pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

// Standard content card (after ps5upload's components/Card): one surface,
// one radius, an optional header (icon + title + subtitle + right-side
// actions) and an optional footer row. Children go to the default
// property (the body); existing call sites that anchor their own
// ColumnLayout to the card keep working — with no title the body fills
// the card exactly as before.
Rectangle {
    id: cardRoot
    required property Theme theme
    property string title: ""
    property string subtitle: ""
    property string icon: ""
    property bool accentBorder: false

    default property alias contentData: body.data
    property alias headerRightData: headerRight.data
    property alias footerData: footerRow.data

    radius: theme.radiusPanel
    color: theme.cardColor
    border.color: accentBorder ? theme.accent : theme.cardBorder
    border.width: 1

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: cardRoot.title !== "" ? 12 : 0
        spacing: cardRoot.title !== "" ? 10 : 0

        RowLayout {
            id: headerRow
            visible: cardRoot.title !== ""
            Layout.fillWidth: true
            spacing: 8
            Text {
                visible: cardRoot.icon !== ""
                text: cardRoot.icon
                color: cardRoot.theme.accent
                font.pointSize: 15
                Layout.alignment: Qt.AlignVCenter
            }
            ColumnLayout {
                spacing: 0
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Text {
                    text: cardRoot.title
                    color: cardRoot.theme.textColor
                    font.pointSize: 15
                    font.bold: true
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                }
                Text {
                    visible: cardRoot.subtitle !== ""
                    text: cardRoot.subtitle
                    color: cardRoot.theme.subTextColor
                    font.pointSize: 12
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                }
            }
            RowLayout {
                id: headerRight
                spacing: 8
                Layout.alignment: Qt.AlignVCenter
            }
        }

        Item {
            id: body
            Layout.fillWidth: true
            Layout.fillHeight: true
        }

        RowLayout {
            id: footerRow
            visible: footerRow.implicitHeight > 0
            Layout.fillWidth: true
            spacing: 8
        }
    }
}
