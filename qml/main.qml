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
    color: theme.bgColor

    // Standard Qt RTL recipe: QT_LAYOUT_DIRECTION in the QGuiApplication
    // translation context (RTL in the fa .ts) drives
    // Qt.application.layoutDirection. LayoutMirroring is bound on the
    // content root items below (Window itself is not an Item, so setting
    // it here would not reach the content tree).
    readonly property string layoutDirectionMarker: qsTr("QT_LAYOUT_DIRECTION", "QGuiApplication")

    // Typed theme tokens (system/light/dark from the controller): the
    // single Theme instance forwarded to every page/dialog/component.
    Theme {
        id: themeObj
        appController: window.appController
    }
    readonly property Theme theme: themeObj

    onClosing: (close) => {
        if (!appController.quitting) {
            close.accepted = false;
            window.visible = false;
        }
    }

    MainPage {
        theme: window.theme
        appController: window.appController
        onOpenPsiphonRequested: psiphonPage.visible = true
        onOpenLogRequested: logPage.visible = true
    }

    LogPage {
        id: logPage
        theme: window.theme
        appController: window.appController
        onBackRequested: visible = false
    }

    PsiphonPage {
        id: psiphonPage
        theme: window.theme
        appController: window.appController
        onBackRequested: visible = false
    }

    ThemedDialog { theme: window.theme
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
                color: window.theme.textColor
                selectionColor: window.theme.accent
                selectedTextColor: window.theme.onAccentColor
                font.pointSize: 13
            }
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            PButton { theme: window.theme
                text: qsTr("Copy")
                onClicked: {
                    errorEdit.selectAll()
                    errorEdit.copy()
                }
            }
            PButton { theme: window.theme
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
