import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

Item {
    id: mainPage
    anchors.fill: parent
    required property var theme
    signal openPsiphonRequested()
    signal openLogRequested()

    Flickable {
        id: mainFlick
        property var theme: mainPage.theme
        anchors.fill: parent
        LayoutMirroring.enabled: appController.language === "fa"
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
            Image {
                source: "qrc:/icons/PsiphonOverXray.svg"
                // Inside a Layout, width/height are ignored and the SVG's
                // implicit size (1024) takes over, pushing the rest of the
                // UI off-theme. Constrain via Layout properties instead.
                Layout.preferredWidth: 44
                Layout.preferredHeight: 44
                Layout.maximumWidth: 44
                Layout.maximumHeight: 44
                sourceSize.width: 88
                sourceSize.height: 88
                fillMode: Image.PreserveAspectFit
                smooth: true
                Layout.alignment: Qt.AlignVCenter
            }
            ColumnLayout {
                spacing: 1
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                Text {
                    text: qsTr("PsiphonOverXray — Psiphon over Xray")
                    color: theme.textColor
                    font.pointSize: 17
                    font.bold: true
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                }
                Text {
                    text: "v" + appController.version
                    color: theme.subTextColor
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
                    target: appController
                    function onUiStateChanged() {
                        if (appController.running && !heroColumn.wasRunning)
                            heroColumn.elapsedSec = 0
                        heroColumn.wasRunning = appController.running
                    }
                }
                Timer {
                    running: appController.running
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
                    text: appController.running ? qsTr("Connected") : qsTr("Disconnected")
                    color: appController.running ? "#16a34a" : theme.textColor
                    font.pointSize: 22
                    font.bold: true
                }
                Text {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    text: appController.psiphonConnecting
                          ? qsTr("Connecting to Psiphon (%1)...").arg(appController.activeRegionCode)
                          : (appController.psiphonRunning
                             ? qsTr("Psiphon: on (%1)").arg(appController.activeRegionCode)
                             : (appController.running
                                ? qsTr("Engine: on (%1)").arg(appController.engineName)
                                : (theme.hasSelectedConfig ? qsTr("Ready to connect")
                                                           : qsTr("Add a config to get started"))))
                    color: theme.subTextColor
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
                        visible: appController.running
                        opacity: 0.0
                    }
                    SequentialAnimation {
                        running: appController.running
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
                        color: appController.running ? "#16a34a" : (theme.darkMode ? "#1f2937" : "#ffffff")
                        border.color: appController.running ? "#22c55e" : theme.accent
                        border.width: appController.running ? 0 : 2
                        gradient: appController.running ? powerGrad : null
                        opacity: (appController.running || theme.hasSelectedConfig) ? 1.0 : 0.45
                        scale: powerMouse.pressed ? 0.96 : (powerMouse.containsMouse ? 1.04 : 1.0)
                        Behavior on scale { NumberAnimation { duration: 140 } }
                        Behavior on color { ColorAnimation { duration: 200 } }
                        Gradient {
                            id: powerGrad
                            GradientStop { position: 0.0; color: "#22c55e" }
                            GradientStop { position: 1.0; color: "#06b6d4" }
                        }
                        Canvas {
                            id: powerGlyph
                            anchors.centerIn: parent
                            width: 56
                            height: 56
                            property color symColor: appController.running ? "white" : theme.accent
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
                            visible: appController.psiphonConnecting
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
                                running: visible
                            }
                        }
                        MouseArea {
                            id: powerMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: (appController.running || theme.hasSelectedConfig)
                                     && !appController.psiphonConnecting
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: appController.toggleConnect()
                        }
                    }
                }
                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: appController.running ? qsTr("Disconnect") : qsTr("Connect")
                    color: theme.subTextColor
                    font.pointSize: 13
                    font.bold: true
                }
                // Live session stats (only while connected): duration and
                // proxy/tunnel traffic totals + current rates.
                RowLayout {
                    Layout.fillWidth: true
                    visible: appController.running
                    spacing: 8
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: heroColumn.fmtDuration(heroColumn.elapsedSec)
                            color: theme.textColor
                            font.pointSize: 15
                            font.bold: true
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: qsTr("Duration")
                            color: theme.subTextColor
                            font.pointSize: 11
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: heroColumn.fmtBytes(appController.downloadTotalBytes)
                            color: theme.textColor
                            font.pointSize: 15
                            font.bold: true
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: qsTr("Download") + " · " + heroColumn.fmtBytes(appController.downloadRate) + "/s"
                            color: theme.subTextColor
                            font.pointSize: 11
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: heroColumn.fmtBytes(appController.uploadTotalBytes)
                            color: theme.textColor
                            font.pointSize: 15
                            font.bold: true
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: qsTr("Upload") + " · " + heroColumn.fmtBytes(appController.uploadRate) + "/s"
                            color: theme.subTextColor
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
                        opacity: appController.running ? 1.0 : 0.55
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            Layout.minimumWidth: 0
                            text: qsTr("TUN mode")
                            color: theme.textColor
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
                                color: appController.tunMode
                                       ? (tunMouse.containsMouse ? "#3b82f6" : "#2563eb")
                                       : (theme.darkMode ? (tunMouse.containsMouse ? "#4b5563" : "#374151")
                                                         : (tunMouse.containsMouse ? "#9ca3af" : "#d1d5db"))
                                Rectangle {
                                    width: 24
                                    height: 24
                                    radius: 12
                                    y: 3
                                    x: (appController.tunMode !== (appController.language === "fa")) ? parent.width - 27 : 3
                                    color: "white"
                                    Behavior on x { NumberAnimation { duration: 160 } }
                                }
                            }
                            MouseArea {
                                id: tunMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: appController.running
                                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                onClicked: appController.setTunMode(!appController.tunMode)
                            }
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: appController.tunRunning ? qsTr("TUN: on") : qsTr("TUN: off")
                            color: theme.subTextColor
                            font.pointSize: 11
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        opacity: appController.running ? 1.0 : 0.55
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            Layout.minimumWidth: 0
                            text: qsTr("System proxy")
                            color: theme.textColor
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
                                color: appController.systemProxyMode
                                       ? (proxyMouse.containsMouse ? "#3b82f6" : "#2563eb")
                                       : (theme.darkMode ? (proxyMouse.containsMouse ? "#4b5563" : "#374151")
                                                         : (proxyMouse.containsMouse ? "#9ca3af" : "#d1d5db"))
                                Rectangle {
                                    width: 24
                                    height: 24
                                    radius: 12
                                    y: 3
                                    x: (appController.systemProxyMode !== (appController.language === "fa")) ? parent.width - 27 : 3
                                    color: "white"
                                    Behavior on x { NumberAnimation { duration: 160 } }
                                }
                            }
                            MouseArea {
                                id: proxyMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: appController.running
                                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                onClicked: appController.setSystemProxyMode(!appController.systemProxyMode)
                            }
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: appController.proxyApplied ? qsTr("System proxy: on (%1)").arg(appController.appliedProxyPort) : qsTr("System proxy: off")
                            color: theme.subTextColor
                            font.pointSize: 11
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            Layout.minimumWidth: 0
                            text: qsTr("Psiphon")
                            color: theme.textColor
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
                                color: appController.usePsiphon
                                       ? (pSwitchMainMouse.containsMouse ? "#3b82f6" : "#2563eb")
                                       : (theme.darkMode ? (pSwitchMainMouse.containsMouse ? "#4b5563" : "#374151")
                                                         : (pSwitchMainMouse.containsMouse ? "#9ca3af" : "#d1d5db"))
                                Rectangle {
                                    width: 24
                                    height: 24
                                    radius: 12
                                    y: 3
                                    x: (appController.usePsiphon !== (appController.language === "fa")) ? parent.width - 27 : 3
                                    color: "white"
                                    Behavior on x { NumberAnimation { duration: 160 } }
                                }
                            }
                            MouseArea {
                                id: pSwitchMainMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: true
                                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                onClicked: appController.setUsePsiphon(!appController.usePsiphon)
                            }
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: {
                                if (appController.psiphonConnecting)
                                    return qsTr("Connecting to Psiphon (%1)...").arg(appController.activeRegionCode)
                                if (appController.psiphonRunning)
                                    return qsTr("Psiphon: on (%1)").arg(appController.activeRegionCode)
                                return appController.usePsiphon ? qsTr("Psiphon: ready — pick a country") : qsTr("Psiphon: off")
                            }
                            color: theme.subTextColor
                            font.pointSize: 11
                        }
                    }
                }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: theme.cardBorder
                }
                // Country tile: clicking it opens the country picker page.
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 52
                    radius: 10
                    opacity: appController.running ? 1.0 : 0.55
                    color: (pTileMouse.containsMouse && appController.running
                            && !appController.psiphonConnecting)
                           ? (theme.darkMode ? "#1f2937" : "#f3f4f6") : "transparent"
                    MouseArea {
                        id: pTileMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: appController.running && !appController.psiphonConnecting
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
                                color: theme.textColor
                                font.pointSize: 13
                                font.bold: true
                                Layout.minimumWidth: 0
                                elide: Text.ElideRight
                            }
                            Text {
                                text: {
                                    if (appController.psiphonConnecting)
                                        return qsTr("Connecting to Psiphon (%1)...").arg(appController.activeRegionCode)
                                    if (appController.psiphonRunning)
                                        return qsTr("Psiphon: on (%1)").arg(appController.activeRegionCode)
                                    var idx = appController.selectedRegionIndex
                                    if (idx < 0 || idx >= appController.regions.length)
                                        return qsTr("Psiphon: ready — pick a country")
                                    var r = appController.regions[idx]
                                    return r.flag + " " + r.name + " (" + r.code + ")"
                                }
                                color: theme.subTextColor
                                font.pointSize: 11
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }
                        }
                        Text {
                            text: appController.language === "fa" ? "‹" : "›"
                            visible: appController.running && !appController.psiphonConnecting
                            color: theme.subTextColor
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
                        color: theme.textColor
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
                    model: appController.configRows
                    currentIndex: -1
                    delegate: Rectangle {
                        required property var model
                        width: ListView.view.width
                        height: model.isGroup ? 30 : 40
                        radius: 9
                        color: model.isGroup ? "transparent"
                             : (model.selected ? (theme.darkMode ? "#1e3a5f" : "#dbeafe")
                                : (cfgMouse.containsMouse ? (theme.darkMode ? "#1f2937" : "#f3f4f6") : "transparent"))
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 8
                            Text {
                                visible: !model.isGroup && model.selected
                                text: "✓"
                                color: theme.accent
                                font.bold: true
                                font.pointSize: 14
                            }
                            Text {
                                text: (model.collapsed ? "▸ " : "▾ ") + model.name
                                visible: model.isGroup
                                color: theme.subTextColor
                                font.bold: true
                                font.pointSize: 13
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignLeft
                                elide: Text.ElideRight
                            }
                            Text {
                                text: model.name
                                visible: !model.isGroup
                                color: theme.textColor
                                font.pointSize: 13
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignLeft
                                elide: Text.ElideRight
                            }
                            Text {
                                text: model.pingText
                                visible: !model.isGroup && model.pingText !== ""
                                color: model.pingColor
                                font.pointSize: 12
                                font.bold: model.pingTimeout
                            }
                        }
                        MouseArea {
                            id: cfgMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: model.isGroup ? Qt.PointingHandCursor : Qt.ArrowCursor
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onClicked: (mouse) => {
                                if (model.isGroup) {
                                    if (mouse.button === Qt.LeftButton)
                                        appController.toggleGroup(model.entryIndex)
                                    return;
                                }
                                if (mouse.button === Qt.RightButton) {
                                    configMenu.popup()
                                } else {
                                    appController.selectConfig(model.flatIndex)
                                }
                            }
                            Menu {
                                id: configMenu
                                MenuItem {
                                    text: qsTr("Ping this config")
                                    onTriggered: appController.pingConfig(model.flatIndex)
                                }
                                MenuItem {
                                    text: qsTr("Delete")
                                    onTriggered: appController.deleteConfig(model.flatIndex)
                                }
                            }
                        }
                    }
                    Text {
                        anchors.centerIn: parent
                        visible: configList.count === 0
                        text: qsTr("No configs yet. Use Add to import a subscription or a single config.")
                        color: theme.subTextColor
                        font.pointSize: 13
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    PButton { theme: mainFlick.theme
                        text: qsTr("Ping selected")
                        onClicked: appController.pingSelected()
                    }
                    PButton { theme: mainFlick.theme
                        text: qsTr("Ping all")
                        onClicked: appController.pingAllConfigs()
                    }
                    Item { Layout.fillWidth: true }
                }
            }
        }

        // Status pills
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            StatusPill { theme: mainFlick.theme
                Layout.fillWidth: true
                text: appController.xrayRunning
                      ? qsTr("Engine: on (%1)").arg(appController.engineName)
                      : qsTr("Engine: off")
                dotColor: appController.xrayRunning ? "#16a34a" : "#9ca3af"
            }
            StatusPill { theme: mainFlick.theme
                Layout.fillWidth: true
                text: appController.tunMode
                      ? (appController.tunRunning ? qsTr("TUN: on") : qsTr("TUN: off"))
                      : (appController.proxyApplied
                      ? qsTr("System proxy: on (%1)").arg(appController.appliedProxyPort)
                      : qsTr("System proxy: off"))
                dotColor: appController.tunMode
                      ? (appController.tunRunning ? "#16a34a" : "#9ca3af")
                      : (appController.proxyApplied ? "#16a34a" : "#9ca3af")
            }
            StatusPill { theme: mainFlick.theme
                Layout.fillWidth: true
                text: !appController.usePsiphon
                      ? qsTr("Psiphon: off")
                      : (appController.psiphonRunning
                         ? qsTr("Psiphon: on (%1)").arg(appController.activeRegionCode)
                         : qsTr("Psiphon: ready — pick a country"))
                dotColor: !appController.usePsiphon ? "#9ca3af"
                          : (appController.psiphonRunning ? "#16a34a" : "#d97706")
            }
        }

    }
    }

    ThemedDialog { theme: mainPage.theme
        id: subDialog
        title: qsTr("Add subscription")
        dialWidth: 540
        Text {
            text: qsTr("Subscription URL:")
            color: theme.textColor
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 38
            radius: 8
            color: theme.fieldBgColor
            border.color: theme.fieldBorderColor
            border.width: 1
            Text {
                visible: subUrlField.text === ""
                anchors.left: parent.left
                anchors.leftMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                text: "https://example.com/sub/..."
                color: theme.subTextColor
                font.pointSize: 13
            }
            TextInput {
                id: subUrlField
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                verticalAlignment: TextInput.AlignVCenter
                color: theme.textColor
                selectionColor: theme.accent
                selectedTextColor: "white"
                font.pointSize: 13
            }
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            PButton { theme: mainPage.theme
                text: qsTr("Cancel")
                onClicked: subDialog.close()
            }
            PButton { theme: mainPage.theme
                text: qsTr("Fetch & add")
                primary: true
                onClicked: {
                    if (subUrlField.text.trim() !== "") {
                        appController.fetchSubscriptionUrl(subUrlField.text.trim())
                        subDialog.close()
                    }
                }
            }
        }
    }

    ThemedDialog { theme: mainPage.theme
        id: singleDialog
        title: qsTr("Single config")
        dialWidth: 560
        Text {
            text: qsTr("URI link or Xray/sing-box JSON config:")
            color: theme.textColor
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 150
            radius: 10
            color: theme.fieldBgColor
            border.color: theme.fieldBorderColor
            border.width: 1
            Flickable {
                id: singleFlick
                anchors.fill: parent
                anchors.margins: 8
                clip: true
                contentWidth: width
                contentHeight: singleText.contentHeight
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 12 }
                TextEdit {
                    id: singleText
                    width: singleFlick.width
                    height: Math.max(singleFlick.height, contentHeight)
                    color: theme.textColor
                    selectionColor: theme.accent
                    selectedTextColor: "white"
                    font.pointSize: 13
                    wrapMode: TextEdit.Wrap
                }
            }
            Text {
                visible: singleText.text === ""
                anchors.left: parent.left
                anchors.leftMargin: 18
                anchors.top: parent.top
                anchors.topMargin: 16
                text: "vless://..."
                color: theme.subTextColor
                font.pointSize: 13
            }
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            PButton { theme: mainPage.theme
                text: qsTr("Cancel")
                onClicked: singleDialog.close()
            }
            PButton { theme: mainPage.theme
                text: qsTr("Add")
                primary: true
                onClicked: {
                    if (appController.addSingleConfigText(singleText.text)) {
                        singleText.text = ""
                        singleDialog.close()
                    }
                }
            }
        }
    }

    // Settings: label-left / control-right rows inside a themed dialog.
    ThemedDialog { theme: mainPage.theme
        id: settingsDialog
        title: qsTr("Settings")
        dialWidth: 520
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            Text {
                text: qsTr("Appearance")
                color: theme.textColor
                font.pointSize: 13
                font.bold: true
                Layout.fillWidth: true
            }
            PButton { theme: mainPage.theme
                text: qsTr("System")
                primary: appController.themeMode === "system"
                onClicked: appController.setThemeMode("system")
            }
            PButton { theme: mainPage.theme
                text: qsTr("Light")
                primary: appController.themeMode === "light"
                onClicked: appController.setThemeMode("light")
            }
            PButton { theme: mainPage.theme
                text: qsTr("Dark")
                primary: appController.themeMode === "dark"
                onClicked: appController.setThemeMode("dark")
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            Text {
                text: qsTr("Tunnel engine")
                color: theme.textColor
                font.pointSize: 13
                font.bold: true
                Layout.fillWidth: true
            }
            PButton { theme: mainPage.theme
                text: "sing-box"
                primary: appController.tunEngine === "singbox"
                onClicked: appController.setTunEngine("singbox")
            }
            PButton { theme: mainPage.theme
                text: "tun2proxy"
                primary: appController.tunEngine === "tun2proxy"
                onClicked: appController.setTunEngine("tun2proxy")
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            Text {
                text: qsTr("Language")
                color: theme.textColor
                font.pointSize: 13
                font.bold: true
                Layout.fillWidth: true
            }
            PButton { theme: mainPage.theme
                text: qsTr("Persian")
                primary: appController.language === "fa"
                onClicked: appController.setLanguageByCode("fa")
            }
            PButton { theme: mainPage.theme
                text: qsTr("English")
                primary: appController.language === "en"
                onClicked: appController.setLanguageByCode("en")
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            PButton { theme: mainPage.theme
                text: qsTr("Close")
                primary: true
                onClicked: settingsDialog.close()
            }
        }
    }
}
