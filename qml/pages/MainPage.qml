pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

Item {
    id: mainPage
    anchors.fill: parent
    required property var theme
    required property var appController
    signal openPsiphonRequested()
    signal openLogRequested()

    Flickable {
        id: mainFlick
        property var theme: mainPage.theme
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
                Text {
                    text: "v" + mainPage.appController.version
                    color: mainPage.theme.subTextColor
                    font.pointSize: 11
                    horizontalAlignment: Text.AlignLeft
                }
            }
            Item { Layout.fillWidth: true }
            PButton { theme: mainFlick.theme
                text: qsTr("Log")
                onClicked: mainPage.openLogRequested()
            }
            PButton { theme: mainFlick.theme
                text: qsTr("⚙ Settings")
                onClicked: settingsDialog.open()
            }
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
                function fmtBytes(b) {
                    if (!b || b < 1024)
                        return Math.round(b || 0) + " B"
                    var units = ["KB", "MB", "GB", "TB"]
                    var v = b / 1024
                    var i = 0
                    while (v >= 1024 && i < units.length - 1) {
                        v /= 1024
                        i++
                    }
                    return v.toFixed(1) + " " + units[i]
                }
                function fmtDuration(s) {
                    function pad(n) { return (n < 10 ? "0" : "") + n }
                    return pad(Math.floor(s / 3600)) + ":" + pad(Math.floor(s % 3600 / 60)) + ":" + pad(s % 60)
                }
                Text {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    text: mainPage.appController.running ? qsTr("Connected") : qsTr("Disconnected")
                    color: mainPage.appController.running ? "#16a34a" : mainPage.theme.textColor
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
                        border.color: "#22c55e"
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
                        color: mainPage.appController.running ? "#16a34a" : (mainPage.theme.darkMode ? "#1f2937" : "#ffffff")
                        border.color: mainPage.appController.running ? "#22c55e" : mainPage.theme.accent
                        border.width: mainPage.appController.running ? 0 : 2
                        gradient: mainPage.appController.running ? powerGrad : null
                        opacity: (mainPage.appController.running || mainPage.theme.hasSelectedConfig) ? 1.0 : 0.45
                        scale: powerMouse.pressed ? 0.96 : (powerMouse.containsMouse ? 1.04 : 1.0)
                        Behavior on scale { NumberAnimation { duration: 140 } }
                        Behavior on color { ColorAnimation { duration: 200 } }
                        Gradient {
                            id: powerGrad
                            GradientStop { position: 0.0; color: "#22c55e" }
                            GradientStop { position: 1.0; color: "#06b6d4" }
                        }
                        Canvas {
                            id: connectSpinner
                            id: powerGlyph
                            anchors.centerIn: parent
                            width: 56
                            height: 56
                            property color symColor: mainPage.appController.running ? "white" : mainPage.theme.accent
                            onSymColorChanged: requestPaint()
                            Component.onCompleted: requestPaint()
                            onPaint: {
                                var ctx = getContext("2d")
                                ctx.reset()
                                ctx.strokeStyle = symColor
                                ctx.lineWidth = 5
                                ctx.lineCap = "round"
                                // Arc leaves a real gap at the top and the
                                // bar stops short of it: the two must not touch.
                                ctx.beginPath()
                                ctx.arc(28, 30, 17, -Math.PI * 0.5 + 0.65, Math.PI * 1.5 - 0.65)
                                ctx.stroke()
                                ctx.beginPath()
                                ctx.moveTo(28, 7)
                                ctx.lineTo(28, 21)
                                ctx.stroke()
                            }
                        }
                        Canvas {
                            anchors.centerIn: parent
                            width: 76
                            height: 76
                            visible: mainPage.appController.psiphonConnecting
                            onPaint: {
                                var ctx = getContext("2d")
                                ctx.reset()
                                ctx.strokeStyle = "white"
                                ctx.lineWidth = 5
                                ctx.lineCap = "round"
                                ctx.beginPath()
                                ctx.arc(width / 2, height / 2, width / 2 - 4, 0, 4.2)
                                ctx.stroke()
                            }
                            Component.onCompleted: requestPaint()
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
                            text: heroColumn.fmtDuration(heroColumn.elapsedSec)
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
                            text: heroColumn.fmtBytes(mainPage.appController.downloadTotalBytes)
                            color: mainPage.theme.textColor
                            font.pointSize: 15
                            font.bold: true
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: qsTr("Download") + " · " + heroColumn.fmtBytes(mainPage.appController.downloadRate) + "/s"
                            color: mainPage.theme.subTextColor
                            font.pointSize: 11
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: heroColumn.fmtBytes(mainPage.appController.uploadTotalBytes)
                            color: mainPage.theme.textColor
                            font.pointSize: 15
                            font.bold: true
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: qsTr("Upload") + " · " + heroColumn.fmtBytes(mainPage.appController.uploadRate) + "/s"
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
                        Item {
                            id: tunSwitch
                            implicitWidth: 54
                            implicitHeight: 30
                            Layout.alignment: Qt.AlignHCenter
                            Rectangle {
                                anchors.fill: parent
                                radius: 15
                                color: mainPage.appController.tunMode
                                       ? (tunMouse.containsMouse ? "#3b82f6" : "#2563eb")
                                       : (mainPage.theme.darkMode ? (tunMouse.containsMouse ? "#4b5563" : "#374151")
                                                         : (tunMouse.containsMouse ? "#9ca3af" : "#d1d5db"))
                                Rectangle {
                                    width: 24
                                    height: 24
                                    radius: 12
                                    y: 3
                                    x: (mainPage.appController.tunMode !== (mainPage.appController.language === "fa")) ? parent.width - 27 : 3
                                    color: "white"
                                    Behavior on x { NumberAnimation { duration: 160 } }
                                }
                            }
                            MouseArea {
                                id: tunMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: mainPage.appController.running
                                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                onClicked: mainPage.appController.setTunMode(!mainPage.appController.tunMode)
                            }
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
                        Item {
                            id: proxySwitch
                            implicitWidth: 54
                            implicitHeight: 30
                            Layout.alignment: Qt.AlignHCenter
                            Rectangle {
                                anchors.fill: parent
                                radius: 15
                                color: mainPage.appController.systemProxyMode
                                       ? (proxyMouse.containsMouse ? "#3b82f6" : "#2563eb")
                                       : (mainPage.theme.darkMode ? (proxyMouse.containsMouse ? "#4b5563" : "#374151")
                                                         : (proxyMouse.containsMouse ? "#9ca3af" : "#d1d5db"))
                                Rectangle {
                                    width: 24
                                    height: 24
                                    radius: 12
                                    y: 3
                                    x: (mainPage.appController.systemProxyMode !== (mainPage.appController.language === "fa")) ? parent.width - 27 : 3
                                    color: "white"
                                    Behavior on x { NumberAnimation { duration: 160 } }
                                }
                            }
                            MouseArea {
                                id: proxyMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: mainPage.appController.running
                                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                onClicked: mainPage.appController.setSystemProxyMode(!mainPage.appController.systemProxyMode)
                            }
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
                        Item {
                            id: pSwitchMain
                            implicitWidth: 54
                            implicitHeight: 30
                            Layout.alignment: Qt.AlignHCenter
                            Rectangle {
                                anchors.fill: parent
                                radius: 15
                                color: mainPage.appController.usePsiphon
                                       ? (pSwitchMainMouse.containsMouse ? "#3b82f6" : "#2563eb")
                                       : (mainPage.theme.darkMode ? (pSwitchMainMouse.containsMouse ? "#4b5563" : "#374151")
                                                         : (pSwitchMainMouse.containsMouse ? "#9ca3af" : "#d1d5db"))
                                Rectangle {
                                    width: 24
                                    height: 24
                                    radius: 12
                                    y: 3
                                    x: (mainPage.appController.usePsiphon !== (mainPage.appController.language === "fa")) ? parent.width - 27 : 3
                                    color: "white"
                                    Behavior on x { NumberAnimation { duration: 160 } }
                                }
                            }
                            MouseArea {
                                id: pSwitchMainMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: mainPage.appController.running
                                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                onClicked: mainPage.appController.setUsePsiphon(!mainPage.appController.usePsiphon)
                            }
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
                           ? (mainPage.theme.darkMode ? "#1f2937" : "#f3f4f6") : "transparent"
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
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 10
                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        text: qsTr("Configs")
                        color: mainPage.theme.textColor
                        font.pointSize: 15
                        font.bold: true
                    }
                    Item { Layout.fillWidth: true }
                    PButton { theme: mainFlick.theme
                        id: addBtn
                        text: qsTr("Add ＋")
                        primary: true
                        onClicked: addMenu.open()
                        Menu {
                            id: addMenu
                            y: addBtn.height
                            MenuItem {
                                text: qsTr("Subscription")
                                onTriggered: subDialog.open()
                            }
                            MenuItem {
                                text: qsTr("Single config")
                                onTriggered: singleDialog.open()
                            }
                        }
                    }
                }
                ListView {
                    id: configList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: mainPage.appController.configRows
                    currentIndex: -1
                    delegate: Rectangle {
                        id: cfgDelegate
                        required property var model
                        width: ListView.view.width
                        height: model.isGroup ? 30 : 40
                        radius: 9
                        color: model.isGroup ? (cfgMouse.containsMouse ? (mainPage.theme.darkMode ? "#1f2937" : "#e5e7eb") : "transparent")
                             : (model.selected ? (mainPage.theme.darkMode ? "#1e3a5f" : "#dbeafe")
                                : (cfgMouse.containsMouse ? (mainPage.theme.darkMode ? "#1f2937" : "#f3f4f6") : "transparent"))
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 8
                            Text {
                                visible: !cfgDelegate.model.isGroup && cfgDelegate.model.selected
                                text: "✓"
                                color: mainPage.theme.accent
                                font.bold: true
                                font.pointSize: 14
                            }
                            Text {
                                text: (cfgDelegate.model.collapsed ? "▸ " : "▾ ") + cfgDelegate.model.name
                                visible: cfgDelegate.model.isGroup
                                color: cfgMouse.containsMouse ? mainPage.theme.textColor : mainPage.theme.subTextColor
                                font.bold: true
                                font.pointSize: 13
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignLeft
                                elide: Text.ElideRight
                            }
                            Text {
                                text: cfgDelegate.model.name
                                visible: !cfgDelegate.model.isGroup
                                color: mainPage.theme.textColor
                                font.pointSize: 13
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignLeft
                                elide: Text.ElideRight
                            }
                            Text {
                                text: cfgDelegate.model.pingText
                                visible: !cfgDelegate.model.isGroup && cfgDelegate.model.pingText !== ""
                                color: cfgDelegate.model.pingColor
                                font.pointSize: 12
                                font.bold: cfgDelegate.model.pingTimeout
                            }
                        }
                        MouseArea {
                            id: cfgMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: cfgDelegate.model.isGroup ? Qt.PointingHandCursor : Qt.ArrowCursor
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onClicked: (mouse) => {
                                if (cfgDelegate.model.isGroup) {
                                    if (mouse.button === Qt.RightButton)
                                        groupMenu.popup()
                                    else if (mouse.button === Qt.LeftButton)
                                        mainPage.appController.toggleGroup(cfgDelegate.model.entryIndex)
                                    return;
                                }
                                if (mouse.button === Qt.RightButton) {
                                    configMenu.popup()
                                } else {
                                    mainPage.appController.selectConfig(cfgDelegate.model.flatIndex)
                                }
                            }
                            Menu {
                                id: groupMenu
                                MenuItem {
                                    text: qsTr("Ping all in this subscription")
                                    onTriggered: mainPage.appController.pingSubscriptionEntry(cfgDelegate.model.entryIndex)
                                }
                                MenuItem {
                                    text: qsTr("Update subscription")
                                    onTriggered: mainPage.appController.updateSubscriptionEntry(cfgDelegate.model.entryIndex)
                                }
                                MenuItem {
                                    text: qsTr("Delete subscription")
                                    onTriggered: mainPage.appController.deleteSubscriptionEntry(cfgDelegate.model.entryIndex)
                                }
                            }
                            Menu {
                                id: configMenu
                                MenuItem {
                                    text: qsTr("Ping this config")
                                    onTriggered: mainPage.appController.pingConfig(cfgDelegate.model.flatIndex)
                                }
                                MenuItem {
                                    text: qsTr("Delete")
                                    onTriggered: mainPage.appController.deleteConfig(cfgDelegate.model.flatIndex)
                                }
                            }
                        }
                    }
                    Text {
                        anchors.centerIn: parent
                        visible: configList.count === 0
                        text: qsTr("No configs yet. Use Add to import a subscription or a single config.")
                        color: mainPage.theme.subTextColor
                        font.pointSize: 13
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

    SettingsDialog { theme: mainPage.theme
        appController: mainPage.appController
        id: settingsDialog
    }
}
