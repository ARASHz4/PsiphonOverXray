pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import "components"
import "pages"

Window {
    id: window
    // Injected by main.cpp as an initial property of this root object
    // (QQmlComponent::create) and passed explicitly to pages/dialogs.
    property var appController
    visible: false
    width: 980
    height: 760
    // Verified by rendering at narrow widths: layout stays intact down
    // to 360 (header title elides, switch labels/stats still fit); below
    // ~340 the switch labels start to clip.
    minimumWidth: 360
    minimumHeight: 480
    title: qsTr("PsiphonOverXray")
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

    MainPage {
        theme: window
        appController: window.appController
        onOpenPsiphonRequested: psiphonPage.visible = true
        onOpenLogRequested: logPage.visible = true
    }

    LogPage {
        id: logPage
        theme: window
        appController: window.appController
        onBackRequested: visible = false
    }

    PsiphonPage {
        id: psiphonPage
        theme: window
        appController: window.appController
        onBackRequested: visible = false
    }

    ThemedDialog { theme: window
        appController: window.appController
        id: errorDialog
        title: qsTr("Error")
        dialWidth: 440
        // Read-only TextEdit so the message can be selected and copied
        // (mouse selection + Cmd+C, or the Copy button below) instead of
        // being trapped in an unselectable label.
        Flickable {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(errorEdit.contentHeight + 16, 200)
            contentWidth: width
            contentHeight: errorEdit.contentHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            TextEdit {
                id: errorEdit
                width: parent.width
                height: Math.max(parent.height, contentHeight)
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.Wrap
                color: window.textColor
                selectionColor: window.accent
                selectedTextColor: "white"
                font.pointSize: 13
            }
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            PButton { theme: window
                text: qsTr("Copy")
                onClicked: {
                    errorEdit.selectAll()
                    errorEdit.copy()
                }
            }
            PButton { theme: window
                text: qsTr("OK")
                primary: true
                onClicked: errorDialog.close()
            }
        }
    }

    Connections {
        target: window.appController
        function onErrorOccurred(message) {
            errorEdit.text = message
            errorDialog.open()
        }
    }
}
