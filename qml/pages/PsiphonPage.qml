pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import QtQuick.Layouts
import "../components"

// Psiphon page: one route of the app shell (layout/AppShell.qml) —
// StackLayout owns sizing/visibility now, so no anchors/visible here.
// Picking a region activates/restarts the tunnel (selectRegion).
Item {
    id: psiphonPage
    required property Theme theme
    required property var appController
    LayoutMirroring.enabled: psiphonPage.appController.language === "fa"
    LayoutMirroring.childrenInherit: true
    Rectangle {
        anchors.fill: parent
        color: psiphonPage.theme.bgColor
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 18
        spacing: 14
        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            Text {
                text: qsTr("Psiphon")
                color: psiphonPage.theme.textColor
                font.pointSize: 18
                font.bold: true
            }
            Shape {
                id: regionSpinner
                visible: psiphonPage.appController.psiphonConnecting
                Layout.preferredWidth: 26
                Layout.preferredHeight: 26
                Layout.alignment: Qt.AlignVCenter
                ShapePath {
                    strokeColor: psiphonPage.theme.accent
                    strokeWidth: 3
                    capStyle: ShapePath.RoundCap
                    fillColor: "transparent"
                    startX: 23; startY: 13
                    PathArc { x: 8; y: 4.34; radiusX: 10; radiusY: 10; useLargeArc: true; direction: PathArc.Clockwise }
                }
                RotationAnimation on rotation {
                    from: 0; to: 360; duration: 900
                    loops: Animation.Infinite
                    running: regionSpinner.visible
                }
            }
        }
    // Psiphon section
    Card { theme: psiphonPage.theme
        id: psiphonCard
        Layout.fillWidth: true
        Layout.fillHeight: true
        opacity: (psiphonPage.appController.usePsiphon && psiphonPage.appController.running) ? 1.0 : 0.55
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 14
            spacing: 10
            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: qsTr("Psiphon country")
                    color: psiphonPage.theme.textColor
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
                // locked until Connect. While a previous tunnel is still
                // connecting, picking another country retargets it.
                enabled: psiphonPage.appController.usePsiphon && psiphonPage.appController.running
                model: psiphonPage.appController.regions
                delegate: Rectangle {
                    id: regionDelegate
                    required property int index
                    required property string code
                    required property string name
                    required property string flag
                    required property string pingText
                    required property string pingColor
                    required property bool pingTimeout
                    required property bool active
                    required property bool selected
                    // Last right-click position for the menu's anchor.
                    property real pressX: 0
                    property real pressY: 0
                    width: ListView.view.width
                    height: 46
                    radius: 12
                    color: selected ? psiphonPage.theme.selectedBg
                         : (regionMouse.containsMouse ? psiphonPage.theme.hoverBg : "transparent")
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 8
                        Text {
                            text: regionDelegate.flag + "  " + regionDelegate.name + " (" + regionDelegate.code + ")"
                            color: psiphonPage.theme.textColor
                            font.pointSize: 14
                            font.bold: regionDelegate.active
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignLeft
                        }
                        Text {
                            visible: regionDelegate.active
                            text: "●"
                            color: psiphonPage.theme.success
                            font.pointSize: 12
                        }
                        Text {
                            text: regionDelegate.pingText
                            color: regionDelegate.pingColor
                            font.pointSize: 12
                            font.bold: regionDelegate.pingTimeout
                        }
                    }
                    MouseArea {
                        id: regionMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        enabled: psiphonPage.appController.usePsiphon && psiphonPage.appController.running
                        onClicked: (mouse) => {
                            if (mouse.button === Qt.RightButton) {
                                regionDelegate.pressX = mouse.x;
                                regionDelegate.pressY = mouse.y;
                                regionMenu.open();
                            } else
                                psiphonPage.appController.selectRegion(regionDelegate.index)
                        }
                        ThemedMenu {
                            id: regionMenu
                            theme: psiphonPage.theme
                            onAboutToShow: {
                                x = regionDelegate.pressX - (psiphonPage.appController.language === "fa" ? width : 0);
                                y = regionDelegate.pressY;
                            }
                            ThemedMenuItem {
                                theme: psiphonPage.theme
                                rtl: psiphonPage.appController.language === "fa"
                                text: qsTr("Ping this country")
                                onTriggered: psiphonPage.appController.pingRegion(regionDelegate.index)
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
                    enabled: psiphonPage.appController.usePsiphon && psiphonPage.appController.xrayRunning && !psiphonPage.appController.psiphonConnecting
                    onClicked: psiphonPage.appController.pingRegion(psiphonPage.appController.selectedRegionIndex)
                }
                Text {
                    text: psiphonPage.appController.psiphonConnecting
                          ? qsTr("Connecting to Psiphon (%1)...").arg(psiphonPage.appController.activeRegionCode)
                          : (psiphonPage.appController.psiphonRunning
                             ? qsTr("Psiphon: on (%1)").arg(psiphonPage.appController.activeRegionCode)
                             : (!psiphonPage.appController.running
                                ? qsTr("Connect first, then pick a country")
                                : qsTr("Psiphon: ready — pick a country")))
                    color: psiphonPage.theme.subTextColor
                    font.pointSize: 12
                }
            }
        }
    }

    }
}
