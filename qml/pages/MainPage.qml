pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Shapes
import "../components"

Item {
    id: mainPage
    // Route of the app shell (layout/AppShell.qml): StackLayout sizes us.
    required property Theme theme
    required property var appController
    signal openPsiphonRequested()
    signal openLogRequested()

    Flickable {
        id: mainFlick
        property Theme theme: mainPage.theme
        anchors.fill: parent
        LayoutMirroring.enabled: mainPage.appController.language === "fa"
        LayoutMirroring.childrenInherit: true
        clip: true
        contentWidth: width
        contentHeight: mainColumn.height + 36
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

    ColumnLayout {
        id: mainColumn
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 18
        height: Math.max(implicitHeight, mainFlick.height - 36)
        spacing: 12

        // Header
        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            ColumnLayout {
                spacing: 1
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Text {
                    text: qsTr("PsiphonOverXray")
                    color: mainPage.theme.textColor
                    font.pointSize: 17
                    font.bold: true
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                }
                // (App version lives only on the About page.)
            }
            Item { Layout.fillWidth: true }
            // Log/Settings navigation lives in the shell sidebar now;
            // this header is only the page title + version.
        }

        // Hero connection card: status headline + big power button.
        // The circle is the Connect/Disconnect toggle (same enable rule as
        // the old full-width button); the ring pulses while connected.
        Card { theme: mainFlick.theme
            Layout.fillWidth: true
            // Card (a plain Rectangle) has no implicit height from its
            // anchored content, so size it from the column explicitly;
            // otherwise the card collapses and the power button lands
            // on top of the header.
            implicitHeight: heroColumn.implicitHeight + 24
            ColumnLayout {
                id: heroColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 12
                spacing: 6
                property int elapsedSec: 0
                property bool wasRunning: false
                Connections {
                    target: mainPage.appController
                    function onUiStateChanged() {
                        if (mainPage.appController.running && !heroColumn.wasRunning)
                            heroColumn.elapsedSec = 0
                        heroColumn.wasRunning = mainPage.appController.running
                    }
                }
                Timer {
                    running: mainPage.appController.running
                    repeat: true
                    interval: 1000
                    onTriggered: heroColumn.elapsedSec++
                }
                Text {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    text: mainPage.appController.running ? qsTr("Connected") : qsTr("Disconnected")
                    color: mainPage.appController.running ? mainPage.theme.success : mainPage.theme.textColor
                    font.pointSize: 22
                    font.bold: true
                }
                Text {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    text: mainPage.appController.psiphonConnecting
                          ? qsTr("Connecting to Psiphon (%1)...").arg(mainPage.appController.activeRegionCode)
                          : (mainPage.appController.psiphonRunning
                             ? qsTr("Psiphon: on (%1)").arg(mainPage.appController.activeRegionCode)
                             : (mainPage.appController.running
                                ? qsTr("Engine: on (%1)").arg(mainPage.appController.engineName)
                                : (mainPage.theme.hasSelectedConfig ? qsTr("Ready to connect")
                                                           : qsTr("Add a config to get started"))))
                    color: mainPage.theme.subTextColor
                    font.pointSize: 13
                    horizontalAlignment: Text.AlignHCenter
                }
                Item {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 140
                    Layout.preferredHeight: 122
                    Rectangle {
                        id: pulseRing
                        anchors.centerIn: parent
                        width: 112
                        height: 112
                        radius: 56
                        color: "transparent"
                        border.color: mainPage.theme.successBright
                        border.width: 2
                        visible: mainPage.appController.running
                        opacity: 0.0
                    }
                    SequentialAnimation {
                        running: mainPage.appController.running
                        loops: Animation.Infinite
                        ParallelAnimation {
                            NumberAnimation { target: pulseRing; property: "scale"; from: 1.0; to: 1.25; duration: 1600; easing.type: Easing.OutCubic }
                            NumberAnimation { target: pulseRing; property: "opacity"; from: 0.45; to: 0.0; duration: 1600; easing.type: Easing.OutCubic }
                        }
                        PropertyAction { target: pulseRing; property: "scale"; value: 1.0 }
                    }
                    Rectangle {
                        id: powerBtn
                        anchors.centerIn: parent
                        width: 112
                        height: 112
                        radius: 56
                        color: mainPage.appController.running ? mainPage.theme.success : mainPage.theme.powerOffBg
                        border.color: mainPage.appController.running ? mainPage.theme.successBright : mainPage.theme.accent
                        border.width: mainPage.appController.running ? 0 : 2
                        gradient: mainPage.appController.running ? powerGrad : null
                        opacity: (mainPage.appController.running || mainPage.theme.hasSelectedConfig) ? 1.0 : 0.45
                        scale: powerMouse.pressed ? 0.96 : (powerMouse.containsMouse ? 1.04 : 1.0)
                        Behavior on scale { NumberAnimation { duration: 140 } }
                        Behavior on color { ColorAnimation { duration: 200 } }
                        Gradient {
                            id: powerGrad
                            GradientStop { position: 0.0; color: mainPage.theme.successBright }
                            GradientStop { position: 1.0; color: mainPage.theme.accent2 }
                        }
                        Shape {
                            id: powerGlyph
                            anchors.centerIn: parent
                            width: 56
                            height: 56
                            property color symColor: mainPage.appController.running ? mainPage.theme.onAccentColor : mainPage.theme.accent
                            ShapePath {
                                strokeColor: powerGlyph.symColor
                                strokeWidth: 5
                                capStyle: ShapePath.RoundCap
                                fillColor: "transparent"
                                // Arc leaves a real gap at the top and the
                                // bar stops short of it: the two must not touch.
                                startX: 38.3; startY: 16.5
                                PathArc { x: 17.7; y: 16.5; radiusX: 17; radiusY: 17; useLargeArc: true; direction: PathArc.Clockwise }
                                PathMove { x: 28; y: 7 }
                                PathLine { x: 28; y: 21 }
                            }
                        }
                        Shape {
                            id: connectSpinner
                            anchors.centerIn: parent
                            width: 76
                            height: 76
                            visible: mainPage.appController.psiphonConnecting
                            ShapePath {
                                strokeColor: mainPage.theme.onAccentColor
                                strokeWidth: 5
                                capStyle: ShapePath.RoundCap
                                fillColor: "transparent"
                                startX: 72; startY: 38
                                PathArc { x: 21; y: 8.6; radiusX: 34; radiusY: 34; useLargeArc: true; direction: PathArc.Clockwise }
                            }
                            RotationAnimation on rotation {
                                from: 0; to: 360; duration: 900
                                loops: Animation.Infinite
                                running: connectSpinner.visible
                            }
                        }
                        MouseArea {
                            id: powerMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: (mainPage.appController.running || mainPage.theme.hasSelectedConfig)
                                     && !mainPage.appController.psiphonConnecting
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: mainPage.appController.toggleConnect()
                        }
                    }
                }
                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: mainPage.appController.running ? qsTr("Disconnect") : qsTr("Connect")
                    color: mainPage.theme.subTextColor
                    font.pointSize: 13
                    font.bold: true
                }
                // Live session stats (only while connected): duration and
                // proxy/tunnel traffic totals + current rates.
                RowLayout {
                    Layout.fillWidth: true
                    visible: mainPage.appController.running
                    spacing: 8
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: mainPage.appController.formatDuration(heroColumn.elapsedSec)
                            color: mainPage.theme.textColor
                            font.pointSize: 15
                            font.bold: true
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: qsTr("Duration")
                            color: mainPage.theme.subTextColor
                            font.pointSize: 11
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: mainPage.appController.formatBytes(mainPage.appController.downloadTotalBytes)
                            color: mainPage.theme.textColor
                            font.pointSize: 15
                            font.bold: true
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: qsTr("Download") + " · " + mainPage.appController.formatBytes(mainPage.appController.downloadRate) + "/s"
                            color: mainPage.theme.subTextColor
                            font.pointSize: 11
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: mainPage.appController.formatBytes(mainPage.appController.uploadTotalBytes)
                            color: mainPage.theme.textColor
                            font.pointSize: 15
                            font.bold: true
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: qsTr("Upload") + " · " + mainPage.appController.formatBytes(mainPage.appController.uploadRate) + "/s"
                            color: mainPage.theme.subTextColor
                            font.pointSize: 11
                        }
                    }
                }
            }
        }

        // Tunnel card: TUN switch + Psiphon country entry point.
        Card { theme: mainFlick.theme
            Layout.fillWidth: true
            implicitHeight: tunnelColumn.implicitHeight + 24
            ColumnLayout {
                id: tunnelColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 12
                spacing: 6
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        opacity: mainPage.appController.running ? 1.0 : 0.55
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            Layout.minimumWidth: 0
                            text: qsTr("TUN mode")
                            color: mainPage.theme.textColor
                            font.pointSize: 13
                            font.bold: true
                        }
                        ThemedSwitch {
                            theme: mainPage.theme
                            checked: mainPage.appController.tunMode
                            rtl: mainPage.appController.language === "fa"
                            enabled: mainPage.appController.running
                            Layout.alignment: Qt.AlignHCenter
                            onToggled: mainPage.appController.setTunMode(!mainPage.appController.tunMode)
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        opacity: mainPage.appController.running ? 1.0 : 0.55
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            Layout.minimumWidth: 0
                            text: qsTr("System proxy")
                            color: mainPage.theme.textColor
                            font.pointSize: 13
                            font.bold: true
                        }
                        ThemedSwitch {
                            theme: mainPage.theme
                            checked: mainPage.appController.systemProxyMode
                            rtl: mainPage.appController.language === "fa"
                            enabled: mainPage.appController.running
                            Layout.alignment: Qt.AlignHCenter
                            onToggled: mainPage.appController.setSystemProxyMode(!mainPage.appController.systemProxyMode)
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        opacity: mainPage.appController.running ? 1.0 : 0.55
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            Layout.minimumWidth: 0
                            text: qsTr("Psiphon")
                            color: mainPage.theme.textColor
                            font.pointSize: 13
                            font.bold: true
                        }
                        ThemedSwitch {
                            theme: mainPage.theme
                            checked: mainPage.appController.usePsiphon
                            rtl: mainPage.appController.language === "fa"
                            enabled: mainPage.appController.running
                            Layout.alignment: Qt.AlignHCenter
                            onToggled: mainPage.appController.setUsePsiphon(!mainPage.appController.usePsiphon)
                        }
                    }
                }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: mainPage.theme.cardBorder
                    visible: mainPage.appController.usePsiphon
                }
                // Country tile: clicking it opens the country picker page.
                // Hidden while the Psiphon switch is off.
                Rectangle {
                    visible: mainPage.appController.usePsiphon
                    Layout.fillWidth: true
                    Layout.preferredHeight: 52
                    radius: 10
                    opacity: mainPage.appController.running ? 1.0 : 0.55
                    // Openable even while a tunnel is still connecting:
                    // picking another country then retargets the tunnel.
                    color: (pTileMouse.containsMouse && mainPage.appController.running)
                           ? mainPage.theme.hoverBg : "transparent"
                    MouseArea {
                        id: pTileMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: mainPage.appController.running
                        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                        onClicked: mainPage.openPsiphonRequested()
                    }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 10
                        ColumnLayout {
                            spacing: 0
                            Layout.fillWidth: true
                            Text {
                                text: qsTr("Psiphon country")
                                color: mainPage.theme.textColor
                                font.pointSize: 13
                                font.bold: true
                                Layout.minimumWidth: 0
                                elide: Text.ElideRight
                            }
                            Text {
                                text: {
                                    if (mainPage.appController.psiphonConnecting)
                                        return qsTr("Connecting to Psiphon (%1)...").arg(mainPage.appController.activeRegionCode)
                                    if (mainPage.appController.psiphonRunning)
                                        return qsTr("Psiphon: on (%1)").arg(mainPage.appController.activeRegionCode)
                                    var idx = mainPage.appController.selectedRegionIndex
                                    if (idx < 0 || idx >= mainPage.appController.regions.length)
                                        return qsTr("Psiphon: ready — pick a country")
                                    var r = mainPage.appController.regions[idx]
                                    return r.flag + " " + r.name + " (" + r.code + ")"
                                }
                                color: mainPage.theme.subTextColor
                                font.pointSize: 11
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }
                        }
                        Text {
                            text: mainPage.appController.language === "fa" ? "‹" : "›"
                            visible: mainPage.appController.running
                            color: mainPage.theme.subTextColor
                            font.pointSize: 20
                            font.bold: true
                        }
                    }
                }
            }
        }

        // Configs card
        Card { theme: mainFlick.theme
            Layout.fillWidth: true
            Layout.minimumHeight: 180
            Layout.fillHeight: true
            title: qsTr("Configs")
            // Standard Card header action (see components/Card.qml).
            headerRightData: PButton { theme: mainFlick.theme
                id: addBtn
                text: qsTr("Add ＋")
                variant: "primary"
                size: "sm"
                onClicked: addMenu.open()
                ThemedMenu {
                    id: addMenu
                    theme: mainFlick.theme
                    y: addBtn.height + 4
                    // RTL: grow leftwards from the button's end edge (width
                    // is already fitted by ThemedMenu's onAboutToShow).
                    onAboutToShow: x = mainPage.appController.language === "fa" ? addBtn.width - width : 0
                    ThemedMenuItem {
                        theme: mainFlick.theme
                        rtl: mainPage.appController.language === "fa"
                        text: qsTr("Subscription")
                        onTriggered: subDialog.open()
                    }
                    ThemedMenuItem {
                        theme: mainFlick.theme
                        rtl: mainPage.appController.language === "fa"
                        text: qsTr("Single config")
                        onTriggered: singleDialog.open()
                    }
                }
            }
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 2
                spacing: 10
                ListView {
                    id: configList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: mainPage.appController.configRows
                    currentIndex: -1
                    delegate: Rectangle {
                        id: cfgDelegate
                        required property bool isGroup
                        required property bool selected
                        required property bool collapsed
                        required property string name
                        required property string pingText
                        required property string pingColor
                        required property bool pingTimeout
                        required property int entryIndex
                        required property int flatIndex
                        // Last right-click position, consumed by the menus'
                        // onAboutToShow to anchor at the cursor.
                        property real pressX: 0
                        property real pressY: 0
                        width: ListView.view.width
                        height: isGroup ? 30 : 40
                        radius: 9
                        color: isGroup ? (cfgMouse.containsMouse ? mainPage.theme.cardBorder : "transparent")
                             : (selected ? mainPage.theme.selectedBg
                                : (cfgMouse.containsMouse ? mainPage.theme.hoverBg : "transparent"))
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 8
                            Text {
                                visible: !cfgDelegate.isGroup && cfgDelegate.selected
                                text: "✓"
                                color: mainPage.theme.accent
                                font.bold: true
                                font.pointSize: 14
                            }
                            Text {
                                text: (cfgDelegate.collapsed ? "▸ " : "▾ ") + cfgDelegate.name
                                visible: cfgDelegate.isGroup
                                color: cfgMouse.containsMouse ? mainPage.theme.textColor : mainPage.theme.subTextColor
                                font.bold: true
                                font.pointSize: 13
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignLeft
                                elide: Text.ElideRight
                            }
                            Text {
                                text: cfgDelegate.name
                                visible: !cfgDelegate.isGroup
                                color: mainPage.theme.textColor
                                font.pointSize: 13
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignLeft
                                elide: Text.ElideRight
                            }
                            Text {
                                text: cfgDelegate.pingText
                                visible: !cfgDelegate.isGroup && cfgDelegate.pingText !== ""
                                color: cfgDelegate.pingColor
                                font.pointSize: 12
                                font.bold: cfgDelegate.pingTimeout
                            }
                        }
                        MouseArea {
                            id: cfgMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: cfgDelegate.isGroup ? Qt.PointingHandCursor : Qt.ArrowCursor
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onClicked: (mouse) => {
                                if (cfgDelegate.isGroup) {
                                    if (mouse.button === Qt.RightButton) {
                                        cfgDelegate.pressX = mouse.x;
                                        cfgDelegate.pressY = mouse.y;
                                        groupMenu.open();
                                    } else if (mouse.button === Qt.LeftButton)
                                        mainPage.appController.toggleGroup(cfgDelegate.entryIndex)
                                    return;
                                }
                                if (mouse.button === Qt.RightButton) {
                                    cfgDelegate.pressX = mouse.x;
                                    cfgDelegate.pressY = mouse.y;
                                    configMenu.open();
                                } else {
                                    mainPage.appController.selectConfig(cfgDelegate.flatIndex)
                                }
                            }
                            ThemedMenu {
                                id: groupMenu
                                theme: mainPage.theme
                                onAboutToShow: {
                                    x = cfgDelegate.pressX - (mainPage.appController.language === "fa" ? width : 0);
                                    y = cfgDelegate.pressY;
                                }
                                ThemedMenuItem {
                                    theme: mainPage.theme
                                    rtl: mainPage.appController.language === "fa"
                                    text: qsTr("Ping all in this subscription")
                                    onTriggered: mainPage.appController.pingSubscriptionEntry(cfgDelegate.entryIndex)
                                }
                                ThemedMenuItem {
                                    theme: mainPage.theme
                                    rtl: mainPage.appController.language === "fa"
                                    text: qsTr("Update subscription")
                                    onTriggered: mainPage.appController.updateSubscriptionEntry(cfgDelegate.entryIndex)
                                }
                                ThemedMenuItem {
                                    theme: mainPage.theme
                                    rtl: mainPage.appController.language === "fa"
                                    text: qsTr("Delete subscription")
                                    onTriggered: mainPage.appController.deleteSubscriptionEntry(cfgDelegate.entryIndex)
                                }
                            }
                            ThemedMenu {
                                id: configMenu
                                theme: mainPage.theme
                                onAboutToShow: {
                                    x = cfgDelegate.pressX - (mainPage.appController.language === "fa" ? width : 0);
                                    y = cfgDelegate.pressY;
                                }
                                ThemedMenuItem {
                                    theme: mainPage.theme
                                    rtl: mainPage.appController.language === "fa"
                                    text: qsTr("Ping this config")
                                    onTriggered: mainPage.appController.pingConfig(cfgDelegate.flatIndex)
                                }
                                ThemedMenuItem {
                                    theme: mainPage.theme
                                    rtl: mainPage.appController.language === "fa"
                                    text: qsTr("Delete")
                                    onTriggered: mainPage.appController.deleteConfig(cfgDelegate.flatIndex)
                                }
                            }
                        }
                    }
                    EmptyState {
                        anchors.centerIn: parent
                        visible: configList.count === 0
                        theme: mainPage.theme
                        icon: "≣"
                        title: qsTr("No configs yet")
                        message: qsTr("Use Add to import a subscription or a single config.")
                        actionText: qsTr("Add ＋")
                        onActionClicked: addMenu.open()
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    PButton { theme: mainFlick.theme
                        text: qsTr("Ping selected")
                        onClicked: mainPage.appController.pingSelected()
                    }
                    PButton { theme: mainFlick.theme
                        text: qsTr("Ping all")
                        onClicked: mainPage.appController.pingAllConfigs()
                    }
                    Item { Layout.fillWidth: true }
                }
            }
        }

    }
    }

    SubscriptionDialog { theme: mainPage.theme
        appController: mainPage.appController
        id: subDialog
    }

    SingleConfigDialog { theme: mainPage.theme
        appController: mainPage.appController
        id: singleDialog
    }
    // Settings is a routed page (route 3 in AppShell), not a dialog here.
}
