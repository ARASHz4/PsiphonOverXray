import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window

Window {
    id: window
    visible: false
    width: 980
    height: 760
    minimumWidth: 640
    minimumHeight: 480
    title: "PsiphonOverXray"
    color: bgColor

    // Standard Qt RTL recipe: QT_LAYOUT_DIRECTION in the QGuiApplication
    // translation context (RTL in the fa .ts) drives
    // Qt.application.layoutDirection. LayoutMirroring is bound on the
    // content root items below (Window itself is not an Item, so setting
    // it here would not reach the content tree).
    readonly property string layoutDirectionMarker: qsTr("QT_LAYOUT_DIRECTION", "QGuiApplication")

    SystemPalette {
        id: sysPal
    }
    // Theme: system (follow OS) / light / dark, chosen in Settings.
    readonly property bool darkMode: appController.themeMode === "dark" ? true
                                   : appController.themeMode === "light" ? false
                                   : sysPal.window.hslLightness < 0.5
    readonly property color bgColor: darkMode ? "#0b1220" : "#f3f5f9"
    readonly property color cardColor: darkMode ? "#111827" : "#ffffff"
    readonly property color cardBorder: darkMode ? "#1f2937" : "#e5e7eb"
    readonly property color textColor: darkMode ? "#e5e7eb" : "#111827"
    readonly property color subTextColor: darkMode ? "#9ca3af" : "#6b7280"
    readonly property color accent: "#2563eb"
    readonly property color accent2: "#06b6d4"
    // Input-field surfaces follow the theme like every other surface
    // (native-styled fields would keep the OS appearance instead).
    readonly property color fieldBgColor: darkMode ? "#0b1220" : "#f9fafb"
    readonly property color fieldBorderColor: darkMode ? "#374151" : "#d1d5db"
    readonly property bool hasSelectedConfig: appController.configRows.some(function(r) { return r.selected; })

    onClosing: (close) => {
        if (!appController.quitting) {
            close.accepted = false;
            window.visible = false;
        }
    }

    // Custom button built from plain items (not a styled Button): the
    // OS-default native style ignores Button background/contentItem
    // customization and its button face camouflages against our light
    // cards. Colors/states are therefore drawn here explicitly so the
    // button stays visible and readable in both light and dark mode.
    component PButton: Rectangle {
        id: btn
        property bool primary: false
        property bool danger: false
        property string text: ""
        property font font: btnLabel.font
        signal clicked()
        implicitHeight: 34
        implicitWidth: btnLabel.implicitWidth + 28
        radius: 10 // Rectangle's own radius; instances may override (e.g. 14)
        color: btn.danger ? (btnMouse.pressed ? "#991b1b" : "#dc2626")
             : btn.primary ? (btnMouse.pressed ? "#1d4ed8" : "#2563eb")
             : (btnMouse.pressed ? pressedColor : (btnMouse.containsMouse ? hoverColor : normalColor))
        gradient: (btn.primary && !btn.danger && !btnMouse.pressed) ? btnGrad : null
        border.color: (btn.primary || btn.danger) ? "transparent" : borderColor
        border.width: (btn.primary || btn.danger) ? 0 : 1
        opacity: btn.enabled ? 1.0 : 0.45
        property color hoverColor: window.darkMode ? "#374151" : "#f3f4f6"
        property color normalColor: window.darkMode ? "#1f2937" : "#ffffff"
        property color pressedColor: window.darkMode ? "#4b5563" : "#e5e7eb"
        property color borderColor: window.darkMode ? "#6b7280" : "#9ca3af"
        Gradient {
            id: btnGrad
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#2563eb" }
            GradientStop { position: 1.0; color: "#06b6d4" }
        }
        Text {
            id: btnLabel
            anchors.centerIn: parent
            width: Math.max(0, btn.width - 16)
            text: btn.text
            color: (btn.primary || btn.danger) ? "white" : window.textColor
            font.pointSize: 13
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        MouseArea {
            id: btnMouse
            anchors.fill: parent
            hoverEnabled: true
            enabled: btn.enabled
            cursorShape: Qt.PointingHandCursor
            onClicked: btn.clicked()
        }
    }

    component Card: Rectangle {
        radius: 16
        color: window.cardColor
        border.color: window.cardBorder
        border.width: 1
    }

    component StatusPill: Rectangle {
        id: pillRoot
        property string text: ""
        property color dotColor: "#9ca3af"
        radius: 11
        implicitHeight: 34
        implicitWidth: pillRow.implicitWidth + 24
        color: window.darkMode ? "#1f2937" : "#eef1f6"
        border.color: window.cardBorder
        RowLayout {
            id: pillRow
            anchors.centerIn: parent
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
                color: window.textColor
                font.pointSize: 12
                font.bold: true
                Layout.alignment: Qt.AlignVCenter
            }
        }
    }

    // Theme-colored modal dialog (custom overlay card). The native Dialog
    // control takes its surface colors from the OS style and ignores our
    // light/dark theme, so dialogs are plain items using window colors.
    component ThemedDialog: Item {
        id: dlgRoot
        property string title: ""
        property int dialWidth: 520
        function open() { visible = true }
        function close() { visible = false }
        anchors.fill: parent
        visible: false
        z: 30
        LayoutMirroring.enabled: appController.language === "fa"
        LayoutMirroring.childrenInherit: true
        Rectangle {
            anchors.fill: parent
            color: "#000000"
            opacity: 0.35
            MouseArea {
                anchors.fill: parent
                onClicked: dlgRoot.close()
            }
        }
        Rectangle {
            anchors.centerIn: parent
            width: Math.min(dlgRoot.dialWidth, window.width * 0.9)
            height: dlgColumn.implicitHeight + 32
            radius: 16
            color: window.cardColor
            border.color: window.cardBorder
            border.width: 1
            MouseArea { anchors.fill: parent; onClicked: {} } // block scrim clicks through the card
            ColumnLayout {
                id: dlgColumn
                anchors.fill: parent
                anchors.margins: 16
                spacing: 12
                Text {
                    visible: dlgRoot.title !== ""
                    text: dlgRoot.title
                    color: window.textColor
                    font.pointSize: 16
                    font.bold: true
                }
            }
        }
        default property alias contentData: dlgColumn.data
    }

    Flickable {
        id: mainFlick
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
                // UI off-window. Constrain via Layout properties instead.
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
                    color: window.textColor
                    font.pointSize: 20
                    font.bold: true
                }
                Text {
                    text: "v" + appController.version
                    color: window.subTextColor
                    font.pointSize: 11
                    horizontalAlignment: Text.AlignLeft
                }
            }
            Item { Layout.fillWidth: true }
            PButton {
                text: qsTr("⚙ Settings")
                onClicked: settingsDialog.open()
            }
        }

        // Configs card
        Card {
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
                        color: window.textColor
                        font.pointSize: 15
                        font.bold: true
                    }
                    Item { Layout.fillWidth: true }
                    PButton {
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
                             : (model.selected ? (window.darkMode ? "#1e3a5f" : "#dbeafe")
                                : (cfgMouse.containsMouse ? (window.darkMode ? "#1f2937" : "#f3f4f6") : "transparent"))
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 8
                            Text {
                                visible: !model.isGroup && model.selected
                                text: "✓"
                                color: window.accent
                                font.bold: true
                                font.pointSize: 14
                            }
                            Text {
                                text: (model.collapsed ? "▸ " : "▾ ") + model.name
                                visible: model.isGroup
                                color: window.subTextColor
                                font.bold: true
                                font.pointSize: 13
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignLeft
                                elide: Text.ElideRight
                            }
                            Text {
                                text: model.name
                                visible: !model.isGroup
                                color: window.textColor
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
                        color: window.subTextColor
                        font.pointSize: 13
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    PButton {
                        text: qsTr("Ping selected")
                        onClicked: appController.pingSelected()
                    }
                    PButton {
                        text: qsTr("Ping all")
                        onClicked: appController.pingAllConfigs()
                    }
                    Item { Layout.fillWidth: true }
                }
            }
        }

        // Connect button
        PButton {
            id: connectBtn
            Layout.fillWidth: true
            implicitHeight: 54
            primary: true
            danger: appController.running
            // No selection + not connected: disabled (dimmed) instead of a
            // click that silently does nothing.
            enabled: appController.running || window.hasSelectedConfig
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
                color: window.textColor
                font.pointSize: 13
                font.bold: true
            }
            Text {
                text: appController.running
                      ? qsTr("All system traffic — needs admin approval once")
                      : qsTr("Connect first, then enable TUN")
                color: window.subTextColor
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
                    color: appController.tunMode ? "#2563eb" : (window.darkMode ? "#374151" : "#d1d5db")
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
                    anchors.fill: parent
                    enabled: appController.running
                    cursorShape: appController.running ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: appController.setTunMode(!appController.tunMode)
                }
            }
        }

        // Psiphon entry point: opens the separate Psiphon page below.
        // Locked until the engine is connected.
        PButton {
            Layout.fillWidth: true
            implicitHeight: 48
            primary: true
            enabled: appController.running
            text: appController.psiphonRunning
                  ? qsTr("Psiphon connected (%1)").arg(appController.activeRegionCode)
                  : qsTr("Connect to Psiphon")
            onClicked: psiphonPage.visible = true
        }

        // Status pills
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            StatusPill {
                Layout.fillWidth: true
                text: appController.xrayRunning
                      ? qsTr("Engine: on (%1)").arg(appController.engineName)
                      : qsTr("Engine: off")
                dotColor: appController.xrayRunning ? "#16a34a" : "#9ca3af"
            }
            StatusPill {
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
            StatusPill {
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
        PButton {
            Layout.fillWidth: true
            implicitHeight: 40
            text: qsTr("Log")
            onClicked: logPage.visible = true
        }

    }
    }

    // Log page: separate full-window page (opened from the Log button).
    Item {
        id: logPage
        anchors.fill: parent
        visible: false
        z: 20
        LayoutMirroring.enabled: appController.language === "fa"
        LayoutMirroring.childrenInherit: true
        Rectangle {
            anchors.fill: parent
            color: window.bgColor
        }
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 18
            spacing: 14
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                PButton {
                    text: qsTr("‹ Back")
                    onClicked: logPage.visible = false
                }
                Text {
                    text: qsTr("Log")
                    color: window.textColor
                    font.pointSize: 18
                    font.bold: true
                }
                Item { Layout.fillWidth: true }
                PButton {
                    text: qsTr("Clear")
                    onClicked: appController.clearLog()
                }
            }
        // Log
        Card {
            Layout.fillWidth: true
            Layout.fillHeight: true
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 8
                Text {
                    text: qsTr("Log")
                    color: window.textColor
                    font.pointSize: 14
                    font.bold: true
                }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 10
                    color: window.fieldBgColor
                    border.color: window.fieldBorderColor
                    border.width: 1
                    Flickable {
                        id: logFlick
                        anchors.fill: parent
                        anchors.margins: 8
                        clip: true
                        contentWidth: width
                        contentHeight: logEdit.contentHeight
                        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 12 }
                        TextEdit {
                            id: logEdit
                            width: logFlick.width
                            height: Math.max(logFlick.height, contentHeight)
                            readOnly: true
                            text: appController.logText
                            color: window.textColor
                            selectionColor: window.accent
                            selectedTextColor: "white"
                            font.family: "Menlo"
                            font.pointSize: 12
                            wrapMode: TextEdit.Wrap
                            onTextChanged: {
                                cursorPosition = length
                                logFlick.contentY = Math.max(0, logFlick.contentHeight - logFlick.height)
                            }
                        }
                    }
                }
            }
        }
        }
    }

    // Psiphon page: separate full-window page opened from the button above.
    // Picking a region here activates/restarts the tunnel (selectRegion).
    Item {
        id: psiphonPage
        anchors.fill: parent
        visible: false
        z: 20
        LayoutMirroring.enabled: appController.language === "fa"
        LayoutMirroring.childrenInherit: true
        Rectangle {
            anchors.fill: parent
            color: window.bgColor
        }
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 18
            spacing: 14
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                PButton {
                    text: qsTr("‹ Back")
                    onClicked: psiphonPage.visible = false
                }
                Text {
                    text: qsTr("Psiphon")
                    color: window.textColor
                    font.pointSize: 18
                    font.bold: true
                }
            }
        // Psiphon section
        Card {
            id: psiphonCard
            Layout.fillWidth: true
            Layout.fillHeight: true
            opacity: (appController.usePsiphon && appController.running) ? 1.0 : 0.55
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 10
                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        text: qsTr("Psiphon region")
                        color: window.textColor
                        font.pointSize: 15
                        font.bold: true
                    }
                    Item { Layout.fillWidth: true }
                    // Psiphon on/off switch
                    Item {
                        id: pSwitch
                        implicitWidth: 54
                        implicitHeight: 30
                        Layout.alignment: Qt.AlignVCenter
                        Rectangle {
                            anchors.fill: parent
                            radius: 15
                            color: appController.usePsiphon ? "#2563eb" : (window.darkMode ? "#374151" : "#d1d5db")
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
                        Text {
                            text: qsTr("Psiphon")
                            color: window.subTextColor
                            font.pointSize: 12
                            anchors.right: parent.left
                            anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: appController.setUsePsiphon(!appController.usePsiphon)
                        }
                    }
                }
                ListView {
                    id: regionList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    // Region picking only makes sense once the engine is up:
                    // locked until Connect, like the widget UI has always been.
                    enabled: appController.usePsiphon && appController.running
                    model: appController.regions
                    delegate: Rectangle {
                        required property var model
                        width: ListView.view.width
                        height: 38
                        radius: 9
                        color: model.selected ? (window.darkMode ? "#1e3a5f" : "#dbeafe") : "transparent"
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 8
                            Text {
                                text: model.flag + "  " + model.code
                                color: window.textColor
                                font.pointSize: 14
                                font.bold: model.active
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignLeft
                            }
                            Text {
                                visible: model.active
                                text: "●"
                                color: "#16a34a"
                                font.pointSize: 12
                            }
                            Text {
                                text: model.pingText
                                color: model.pingColor
                                font.pointSize: 12
                                font.bold: model.pingTimeout
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            enabled: appController.usePsiphon && appController.running
                            onClicked: (mouse) => {
                                if (mouse.button === Qt.RightButton)
                                    regionMenu.popup()
                                else
                                    appController.selectRegion(model.index)
                            }
                            Menu {
                                id: regionMenu
                                MenuItem {
                                    text: qsTr("Ping this region")
                                    onTriggered: appController.pingRegion(model.index)
                                }
                            }
                        }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    PButton {
                        text: qsTr("Ping selected region")
                        enabled: appController.usePsiphon && appController.xrayRunning
                        onClicked: appController.pingRegion(appController.selectedRegionIndex)
                    }
                    Text {
                        text: appController.psiphonRunning
                              ? qsTr("Psiphon: on (%1)").arg(appController.activeRegionCode)
                              : (!appController.running
                                 ? qsTr("Connect first, then pick a region")
                                 : qsTr("Psiphon: ready — pick a region"))
                        color: window.subTextColor
                        font.pointSize: 12
                    }
                }
            }
        }

        }
    }

    ThemedDialog {
        id: subDialog
        title: qsTr("Add subscription")
        dialWidth: 540
        Text {
            text: qsTr("Subscription URL:")
            color: window.textColor
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 38
            radius: 8
            color: window.fieldBgColor
            border.color: window.fieldBorderColor
            border.width: 1
            Text {
                visible: subUrlField.text === ""
                anchors.left: parent.left
                anchors.leftMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                text: "https://example.com/sub/..."
                color: window.subTextColor
                font.pointSize: 13
            }
            TextInput {
                id: subUrlField
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                verticalAlignment: TextInput.AlignVCenter
                color: window.textColor
                selectionColor: window.accent
                selectedTextColor: "white"
                font.pointSize: 13
            }
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            PButton {
                text: qsTr("Cancel")
                onClicked: subDialog.close()
            }
            PButton {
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

    ThemedDialog {
        id: singleDialog
        title: qsTr("Single config")
        dialWidth: 560
        Text {
            text: qsTr("URI link or Xray/sing-box JSON config:")
            color: window.textColor
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 150
            radius: 10
            color: window.fieldBgColor
            border.color: window.fieldBorderColor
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
                    color: window.textColor
                    selectionColor: window.accent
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
                color: window.subTextColor
                font.pointSize: 13
            }
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            PButton {
                text: qsTr("Cancel")
                onClicked: singleDialog.close()
            }
            PButton {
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

    ThemedDialog {
        id: errorDialog
        title: qsTr("Error")
        dialWidth: 440
        Text {
            id: errorText
            color: window.textColor
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            PButton {
                text: qsTr("OK")
                primary: true
                onClicked: errorDialog.close()
            }
        }
    }

    // Settings: label-left / control-right rows inside a themed dialog.
    ThemedDialog {
        id: settingsDialog
        title: qsTr("Settings")
        dialWidth: 520
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            Text {
                text: qsTr("Appearance")
                color: window.textColor
                font.pointSize: 13
                font.bold: true
                Layout.fillWidth: true
            }
            PButton {
                text: qsTr("System")
                primary: appController.themeMode === "system"
                onClicked: appController.setThemeMode("system")
            }
            PButton {
                text: qsTr("Light")
                primary: appController.themeMode === "light"
                onClicked: appController.setThemeMode("light")
            }
            PButton {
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
                color: window.textColor
                font.pointSize: 13
                font.bold: true
                Layout.fillWidth: true
            }
            PButton {
                text: "sing-box"
                primary: appController.tunEngine === "singbox"
                onClicked: appController.setTunEngine("singbox")
            }
            PButton {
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
                color: window.textColor
                font.pointSize: 13
                font.bold: true
                Layout.fillWidth: true
            }
            PButton {
                text: qsTr("Persian")
                primary: appController.language === "fa"
                onClicked: appController.setLanguageByCode("fa")
            }
            PButton {
                text: qsTr("English")
                primary: appController.language === "en"
                onClicked: appController.setLanguageByCode("en")
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            PButton {
                text: qsTr("Close")
                primary: true
                onClicked: settingsDialog.close()
            }
        }
    }

    Connections {
        target: appController
        function onErrorOccurred(message) {
            errorText.text = message
            errorDialog.open()
        }
    }
}
