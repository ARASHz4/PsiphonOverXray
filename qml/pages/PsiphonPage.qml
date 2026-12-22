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
                text: (appController.language === "fa" ? "› " : "‹ ") + qsTr("Back")
                onClicked: psiphonPage.backRequested()
            }
            Text {
                text: qsTr("Psiphon")
                color: theme.textColor
                font.pointSize: 18
                font.bold: true
            }
            Canvas {
                visible: appController.psiphonConnecting
                Layout.preferredWidth: 26
                Layout.preferredHeight: 26
                Layout.alignment: Qt.AlignVCenter
                onPaint: {
                    var ctx = getContext("2d")
                    ctx.reset()
                    ctx.strokeStyle = theme.accent
                    ctx.lineWidth = 3
                    ctx.lineCap = "round"
                    ctx.beginPath()
                    ctx.arc(width / 2, height / 2, width / 2 - 3, 0, 4.2)
                    ctx.stroke()
                }
                Component.onCompleted: requestPaint()
                RotationAnimation on rotation {
                    from: 0; to: 360; duration: 900
                    loops: Animation.Infinite
                    running: visible
                }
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
                    text: qsTr("Psiphon country")
                    color: theme.textColor
                    font.pointSize: 15
                    font.bold: true
                }
                // (Psiphon on/off switch lives on the main page; this page
                // is only for picking the region.)
                Item { Layout.fillWidth: true }
            }
            ListView {
                id: regionList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                // Region picking only makes sense once the engine is up:
                // locked until Connect, like the widget UI has always been.
                enabled: appController.usePsiphon && appController.running && !appController.psiphonConnecting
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
                        enabled: appController.usePsiphon && appController.running && !appController.psiphonConnecting
                        onClicked: (mouse) => {
                            if (mouse.button === Qt.RightButton)
                                regionMenu.popup()
                            else
                                appController.selectRegion(model.index)
                        }
                        Menu {
                            id: regionMenu
                            MenuItem {
                                text: qsTr("Ping this country")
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
                    text: qsTr("Ping selected country")
                    enabled: appController.usePsiphon && appController.xrayRunning && !appController.psiphonConnecting
                    onClicked: appController.pingRegion(appController.selectedRegionIndex)
                }
                Text {
                    text: appController.psiphonConnecting
                          ? qsTr("Connecting to Psiphon (%1)...").arg(appController.activeRegionCode)
                          : (appController.psiphonRunning
                             ? qsTr("Psiphon: on (%1)").arg(appController.activeRegionCode)
                             : (!appController.running
                                ? qsTr("Connect first, then pick a country")
                                : qsTr("Psiphon: ready — pick a country")))
                    color: theme.subTextColor
                    font.pointSize: 12
                }
            }
        }
    }

    }
}
