pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import "../components"

// Desktop sidebar (after ps5upload's layout/Sidebar + layout/navItems):
// the navigation catalogue is declared here as data+delegate rows only —
// brand header on top, route rows in the middle, connection status and
// Settings pinned to the bottom. `currentIndex` is the route; AppShell
// binds its StackLayout to it. Below ~640px the rail collapses to icons.
Rectangle {
    id: sidebar
    required property Theme theme
    required property var appController
    property int currentIndex: 0
    // Driven by the shell from the WINDOW width (the sidebar's own width
    // is always < 640, so it cannot decide this itself).
    property bool compact: false
    signal navigated(int index)

    Layout.preferredWidth: compact ? 60 : 208
    Layout.fillHeight: true
    color: theme.sidebarBg

    // Edge line against the content canvas (kept on the end side so RTL
    // mirroring puts it between rail and content either way).
    Rectangle {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        width: 1
        color: sidebar.theme.cardBorder
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 6

        // Brand header
        RowLayout {
            visible: !sidebar.compact
            Layout.fillWidth: true
            Layout.bottomMargin: 8
            spacing: 8
            Text {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: qsTr("PsiphonOverXray")
                color: sidebar.theme.textColor
                font.pointSize: 15
                font.bold: true
                elide: Text.ElideRight
            }
            Text {
                text: "v" + sidebar.appController.version
                color: sidebar.theme.subTextColor
                font.pointSize: 11
            }
        }
        Text {
            visible: sidebar.compact
            Layout.fillWidth: true
            Layout.bottomMargin: 8
            horizontalAlignment: Text.AlignHCenter
            text: "P"
            color: sidebar.theme.textColor
            font.pointSize: 17
            font.bold: true
        }

        // Route rows. Indices are the shell's route table:
        // 0 home (configs + connect), 1 Psiphon country, 2 log, 3 settings,
        // 4 about.
        NavButton {
            theme: sidebar.theme
            icon: "⌂"
            label: qsTr("Home")
            selected: sidebar.currentIndex === 0
            compact: sidebar.compact
            iconPointSize: 26
            onClicked: sidebar.navigated(0)
        }
        NavButton {
            theme: sidebar.theme
            // Letter P (for Psiphon), not a bare circle glyph: a circle
            // reads oversized next to the outline icons at any point size.
            icon: "P"
            label: qsTr("Psiphon")
            selected: sidebar.currentIndex === 1
            compact: sidebar.compact
            iconPointSize: 22
            iconBold: true
            onClicked: sidebar.navigated(1)
        }
        NavButton {
            theme: sidebar.theme
            icon: "☰"
            label: qsTr("Log")
            selected: sidebar.currentIndex === 2
            compact: sidebar.compact
            iconPointSize: 23
            onClicked: sidebar.navigated(2)
        }
        NavButton {
            theme: sidebar.theme
            icon: "ⓘ"
            label: qsTr("About")
            selected: sidebar.currentIndex === 4
            compact: sidebar.compact
            iconPointSize: 23
            onClicked: sidebar.navigated(4)
        }

        Item { Layout.fillHeight: true }

        // Connection status, pinned above Settings.
        StatusPill {
            theme: sidebar.theme
            Layout.fillWidth: true
            Layout.bottomMargin: 8
            visible: !sidebar.compact
            text: sidebar.appController.running
                  ? (sidebar.appController.psiphonRunning
                     ? qsTr("Psiphon: on (%1)").arg(sidebar.appController.activeRegionCode)
                     : qsTr("Engine: on (%1)").arg(sidebar.appController.engineName))
                  : qsTr("Disconnected")
            dotColor: sidebar.appController.running ? sidebar.theme.success : sidebar.theme.danger
        }
        Rectangle {
            visible: sidebar.compact
            Layout.alignment: Qt.AlignHCenter
            Layout.bottomMargin: 8
            Layout.preferredWidth: 10
            Layout.preferredHeight: 10
            radius: 5
            color: sidebar.appController.running ? sidebar.theme.success : sidebar.theme.danger
        }

        NavButton {
            theme: sidebar.theme
            icon: "⚙"
            label: qsTr("Settings")
            selected: sidebar.currentIndex === 3
            compact: sidebar.compact
            iconPointSize: 21
            onClicked: sidebar.navigated(3)
        }
    }
}
