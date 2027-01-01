pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

// About page: one route of the app shell (layout/AppShell.qml, route 4) —
// StackLayout owns sizing/visibility. Shows the app icon, name, version,
// a one-paragraph description, and the bundled helper tools' versions
// (queried asynchronously by AppController::refreshToolVersions via each
// binary's own version command; refreshed whenever the page is shown).
Item {
    id: aboutPage
    required property Theme theme
    required property var appController
    LayoutMirroring.enabled: aboutPage.appController.language === "fa"
    LayoutMirroring.childrenInherit: true

    onVisibleChanged: if (visible)
                          aboutPage.appController.refreshToolVersions()

    // One bundled-tool row: mono name on the start side, version on the end.
    component ToolRow: RowLayout {
        id: toolRow
        required property Theme theme
        property string toolName: ""
        property string toolVersion: ""
        Layout.fillWidth: true
        spacing: 12
        Text {
            text: toolRow.toolName
            color: aboutPage.theme.textColor
            font.pointSize: 14
            font.bold: true
            font.family: "Menlo"
        }
        Item { Layout.fillWidth: true }
        Text {
            text: toolRow.toolVersion !== "" ? toolRow.toolVersion : qsTr("Checking…")
            color: aboutPage.theme.subTextColor
            font.pointSize: 13
            font.family: "Menlo"
            elide: Text.ElideRight
            Layout.maximumWidth: 520
        }
    }

    Rectangle {
        anchors.fill: parent
        color: aboutPage.theme.bgColor
    }

    Flickable {
        id: flick
        anchors.fill: parent
        contentWidth: width
        contentHeight: pageColumn.height + 44
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        ColumnLayout {
            id: pageColumn
            x: Math.max(22, (flick.width - Math.min(flick.width - 44, 720)) / 2)
            y: 22
            width: Math.min(flick.width - 44, 720)
            height: Math.max(implicitHeight, flick.height - 44)
            spacing: 18

            Text {
                text: qsTr("About")
                color: aboutPage.theme.textColor
                font.pointSize: 22
                font.bold: true
            }

            // Hero card: app icon, name, version pill. (Plain Rectangle with
            // an explicit implicit height — a Card without fillHeight would
            // collapse its body to zero height and overflow.)
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: heroCol.implicitHeight + 44
                radius: aboutPage.theme.radiusPanel
                color: aboutPage.theme.cardColor
                border.color: aboutPage.theme.cardBorder
                border.width: 1
                ColumnLayout {
                    id: heroCol
                    anchors.fill: parent
                    anchors.margins: 22
                    spacing: 12
                    Image {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: 144
                        Layout.preferredHeight: 144
                        source: "qrc:/icons/PsiphonOverXray.png"
                        smooth: true
                    }
                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: "PsiphonOverXray"
                        color: aboutPage.theme.textColor
                        font.pointSize: 24
                        font.bold: true
                    }
                    Rectangle {
                        Layout.alignment: Qt.AlignHCenter
                        implicitWidth: versionText.implicitWidth + 24
                        implicitHeight: 28
                        radius: 14
                        color: aboutPage.theme.pillBg
                        border.color: aboutPage.theme.cardBorder
                        border.width: 1
                        Text {
                            id: versionText
                            anchors.centerIn: parent
                            text: "v" + aboutPage.appController.version
                            color: aboutPage.theme.subTextColor
                            font.pointSize: 13
                            font.bold: true
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: qsTr("Route your traffic through Xray or sing-box — optionally chained through a Psiphon tunnel for the chosen exit region. Import configs from subscriptions or single links, connect in one click, and optionally enable TUN mode to capture all system traffic.")
                        color: aboutPage.theme.subTextColor
                        font.pointSize: 13
                        wrapMode: Text.Wrap
                    }
                }
            }

            // Bundled tool versions (from each binary's version output).
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: toolsCol.implicitHeight + 36
                radius: aboutPage.theme.radiusPanel
                color: aboutPage.theme.cardColor
                border.color: aboutPage.theme.cardBorder
                border.width: 1
                ColumnLayout {
                    id: toolsCol
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 12
                    Text {
                        text: qsTr("Bundled tools")
                        color: aboutPage.theme.textColor
                        font.pointSize: 15
                        font.bold: true
                    }
                    ToolRow { theme: aboutPage.theme
                        toolName: "xray"
                        toolVersion: aboutPage.appController.xrayVersion
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: aboutPage.theme.cardBorder
                    }
                    ToolRow { theme: aboutPage.theme
                        toolName: "sing-box"
                        toolVersion: aboutPage.appController.singBoxVersion
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: aboutPage.theme.cardBorder
                    }
                    ToolRow { theme: aboutPage.theme
                        visible: Qt.platform.os !== "windows" // no tun2proxy on Windows
                        toolName: "tun2proxy"
                        toolVersion: aboutPage.appController.tun2ProxyVersion
                    }
                    Rectangle {
                        visible: Qt.platform.os !== "windows"
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: aboutPage.theme.cardBorder
                    }
                    ToolRow { theme: aboutPage.theme
                        toolName: "psiphon-tunnel-core"
                        toolVersion: aboutPage.appController.psiphonVersion
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Item { Layout.fillWidth: true }
                        PButton { theme: aboutPage.theme
                            text: qsTr("Refresh")
                            onClicked: aboutPage.appController.refreshToolVersions()
                        }
                    }
                }
            }

            Item { Layout.fillHeight: true }
        }
    }
}
