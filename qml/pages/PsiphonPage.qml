import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

// Psiphon page: separate full-window page opened from the button above.
// Picking a region here activates/restarts the tunnel (selectRegion).
Item {
    id: psiphonPage
    required property var theme
    signal backRequested()
    anchors.fill: parent
    visible: false
    z: 20
    LayoutMirroring.enabled: appController.language === "fa"
    LayoutMirroring.childrenInherit: true
    Rectangle {
        anchors.fill: parent
        color: theme.bgColor
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 18
        spacing: 14
        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            PButton { theme: psiphonPage.theme
                text: qsTr("‹ Back")
                onClicked: psiphonPage.backRequested()
            }
            Text {
                text: qsTr("Psiphon")
                color: theme.textColor
                font.pointSize: 18
                font.bold: true
            }
        }
    // Psiphon section
    Card { theme: psiphonPage.theme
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
                    color: theme.textColor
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
                        color: appController.usePsiphon
                               ? (pSwitchMouse.containsMouse ? "#3b82f6" : "#2563eb")
                               : (theme.darkMode ? (pSwitchMouse.containsMouse ? "#4b5563" : "#374151")
                                                 : (pSwitchMouse.containsMouse ? "#9ca3af" : "#d1d5db"))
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
                        color: theme.subTextColor
                        font.pointSize: 12
                        anchors.right: parent.left
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    MouseArea {
                        id: pSwitchMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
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
                    height: 46
                    radius: 12
                    color: model.selected ? (theme.darkMode ? "#1e3a5f" : "#dbeafe")
                         : (regionMouse.containsMouse ? (theme.darkMode ? "#1f2937" : "#f3f4f6") : "transparent")
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 8
                        Text {
                            text: model.flag + "  " + model.name + " (" + model.code + ")"
                            color: theme.textColor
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
                        id: regionMouse
                        anchors.fill: parent
                        hoverEnabled: true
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
                PButton { theme: psiphonPage.theme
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
                    color: theme.subTextColor
                    font.pointSize: 12
                }
            }
        }
    }

    }
}
