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
    signal openSettingsRequested()
    onOpenSettingsRequested: settingsDialog.open()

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
        spacing: 14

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
                Text {
                    text: qsTr("PsiphonOverXray — Psiphon over Xray")
                    color: theme.textColor
                    font.pointSize: 20
                    font.bold: true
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
                text: qsTr("⚙ Settings")
                onClicked: mainPage.openSettingsRequested()
            }
        }

        // Configs card
        Card { theme: mainFlick.theme
            Layout.fillWidth: true
            Layout.minimumHeight: 235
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

        // Connect button
        PButton { theme: mainFlick.theme
            id: connectBtn
            Layout.fillWidth: true
            implicitHeight: 54
            primary: true
            danger: appController.running
            // No selection + not connected: disabled (dimmed) instead of a
            // click that silently does nothing.
            enabled: appController.running || theme.hasSelectedConfig
            radius: 14
            font.pointSize: 17
            font.bold: true
            text: appController.running ? qsTr("Disconnect") : qsTr("Connect")
            onClicked: appController.toggleConnect()
        }

        // TUN mode switch (replaces system proxy; captures all traffic).
        // Locked until the engine is connected; the stored on/off state is
        // preserved (and applied on Connect) while locked.
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            opacity: appController.running ? 1.0 : 0.55
            Text {
                text: qsTr("TUN mode")
                color: theme.textColor
                font.pointSize: 13
                font.bold: true
            }
            Text {
                text: appController.running
                      ? qsTr("All system traffic — needs admin approval once")
                      : qsTr("Connect first, then enable TUN")
                color: theme.subTextColor
                font.pointSize: 11
                Layout.fillWidth: true
                elide: Text.ElideRight
            }
            Item {
                id: tunSwitch
                implicitWidth: 54
                implicitHeight: 30
                Layout.alignment: Qt.AlignVCenter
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
                    cursorShape: appController.running ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: appController.setTunMode(!appController.tunMode)
                }
            }
        }

        // Psiphon entry point: opens the separate Psiphon page below.
        // Locked until the engine is connected.
        PButton { theme: mainFlick.theme
            Layout.fillWidth: true
            implicitHeight: 48
            primary: true
            enabled: appController.running
            text: appController.psiphonRunning
                  ? qsTr("Psiphon connected (%1)").arg(appController.activeRegionCode)
                  : qsTr("Connect to Psiphon")
            onClicked: mainPage.openPsiphonRequested()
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
                      ? (appController.running ? qsTr("TUN: on") : qsTr("TUN: off"))
                      : (appController.proxyApplied
                      ? qsTr("System proxy: on (%1)").arg(appController.appliedProxyPort)
                      : qsTr("System proxy: off"))
                dotColor: appController.tunMode
                      ? (appController.running ? "#16a34a" : "#9ca3af")
                      : (appController.proxyApplied ? "#16a34a" : "#9ca3af")
            }
            StatusPill { theme: mainFlick.theme
                Layout.fillWidth: true
                text: !appController.usePsiphon
                      ? qsTr("Psiphon: off")
                      : (appController.psiphonRunning
                         ? qsTr("Psiphon: on (%1)").arg(appController.activeRegionCode)
                         : qsTr("Psiphon: ready — pick a region"))
                dotColor: !appController.usePsiphon ? "#9ca3af"
                          : (appController.psiphonRunning ? "#16a34a" : "#d97706")
            }
        }

        // Log entry point: opens the separate Log page further below.
        PButton { theme: mainFlick.theme
            Layout.fillWidth: true
            implicitHeight: 40
            text: qsTr("Log")
            onClicked: mainPage.openLogRequested()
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
