pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"
import "../layout"

// Settings page: one route of the app shell (layout/AppShell.qml, route 3)
// — StackLayout owns sizing/visibility, so no anchors/visible here. Unlike
// the old modal dialog (label-left / buttons-right rows), this is a
// two-pane page after macOS Settings: a category rail on the start side
// and a detail pane whose choices are large selectable cards (theme
// previews, engine rows with descriptions, language tiles). Every choice
// still calls the same AppController setters as the dialog did, and takes
// effect immediately — there is no OK/Close.
Item {
    id: settingsPage
    required property Theme theme
    required property var appController
    LayoutMirroring.enabled: settingsPage.appController.language === "fa"
    LayoutMirroring.childrenInherit: true

    // 0 = appearance, 1 = tunnel engine, 2 = language (rail + detail stack).
    property int section: 0
    readonly property bool narrow: settingsPage.width < 640

    // A large selectable card for the appearance and language panes:
    // a preview area on top (theme mock / big native glyph), the choice
    // label below, and a check badge in the corner when selected.
    component ChoiceCard: Rectangle {
        id: card
        required property Theme theme
        property string title: ""
        property string subtitle: ""
        property string glyph: ""
        // 0 light preview, 1 dark preview, 2 split system preview, 3 glyph.
        property int previewMode: 0
        property bool selected: false
        property bool cardEnabled: true
        signal clicked()

        Layout.fillWidth: true
        Layout.preferredHeight: 168
        radius: settingsPage.theme.radiusPanel
        color: settingsPage.theme.cardColor
        border.color: card.selected ? settingsPage.theme.accent
                                    : (cardMouse.containsMouse ? settingsPage.theme.buttonBorder
                                                               : settingsPage.theme.cardBorder)
        border.width: card.selected ? 2 : 1
        opacity: card.cardEnabled ? 1.0 : 0.45
        clip: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Preview area: an inset rounded panel (with its own border, so
            // the dark/system previews stay readable on a dark window).
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

            Rectangle {
                id: previewBg
                anchors.fill: parent
                anchors.margins: 10
                radius: 10
                color: card.previewMode === 1 ? "#1e1e20"
                       : card.previewMode === 3 ? settingsPage.theme.hoverBg
                       : "#f5f5f7"
                border.color: settingsPage.theme.cardBorder
                border.width: 1
                clip: true

                // System preview: light half + dark half.
                RowLayout {
                    visible: card.previewMode === 2
                    anchors.fill: parent
                    spacing: 0
                    Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; color: "#f5f5f7" }
                    Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; color: "#1e1e20" }
                }

                // Mini app mock inside the preview: sidebar strip, card,
                // text lines and an accent dot.
                ColumnLayout {
                    visible: card.previewMode === 0 || card.previewMode === 1
                    anchors.centerIn: parent
                    width: parent.width * 0.62
                    spacing: 6
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Rectangle {
                            Layout.preferredWidth: 10; Layout.preferredHeight: 34; radius: 3
                            color: card.previewMode === 1 ? "#232325" : "#ececf0"
                        }
                        Rectangle {
                            Layout.fillWidth: true; Layout.preferredHeight: 34; radius: 5
                            color: card.previewMode === 1 ? "#2a2a2d" : "#ffffff"
                            ColumnLayout {
                                anchors.fill: parent; anchors.margins: 7; spacing: 4
                                Rectangle {
                                    Layout.preferredWidth: parent.width * 0.55; Layout.preferredHeight: 4; radius: 2
                                    color: card.previewMode === 1 ? "#4b5563" : "#d1d5db"
                                }
                                Rectangle {
                                    Layout.preferredWidth: parent.width * 0.35; Layout.preferredHeight: 4; radius: 2
                                    color: card.previewMode === 1 ? "#4b5563" : "#e3e3e6"
                                }
                            }
                        }
                        Rectangle {
                            Layout.preferredWidth: 8; Layout.preferredHeight: 8; radius: 4
                            color: settingsPage.theme.accent
                            Layout.alignment: Qt.AlignTop
                        }
                    }
                }

                Text {
                    visible: card.previewMode === 3
                    anchors.centerIn: parent
                    text: card.glyph
                    color: settingsPage.theme.textColor
                    font.pointSize: 26
                    font.bold: true
                }
            }
            }

            // Label area.
            ColumnLayout {
                Layout.fillWidth: true
                Layout.margins: 12
                spacing: 2
                Text {
                    text: card.title
                    color: settingsPage.theme.textColor
                    font.pointSize: 14
                    font.bold: true
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Text {
                    visible: card.subtitle !== ""
                    text: card.subtitle
                    color: settingsPage.theme.subTextColor
                    font.pointSize: 12
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
        }

        // Selected check badge (top-end corner; LayoutMirroring flips it).
        Rectangle {
            visible: card.selected
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: 10
            width: 22; height: 22; radius: 11
            color: settingsPage.theme.accent
            Text {
                anchors.centerIn: parent
                text: "✓"
                color: settingsPage.theme.onAccentColor
                font.pointSize: 12
                font.bold: true
            }
        }

        MouseArea {
            id: cardMouse
            anchors.fill: parent
            hoverEnabled: true
            enabled: card.cardEnabled
            cursorShape: Qt.PointingHandCursor
            onClicked: card.clicked()
        }
    }

    // A full-width selectable row for the tunnel-engine pane: icon tile,
    // name + description, and a check badge when selected.
    component ChoiceRow: Rectangle {
        id: rowCard
        required property Theme theme
        property string icon: ""
        property string title: ""
        property string subtitle: ""
        property bool selected: false
        property bool cardEnabled: true
        signal clicked()

        Layout.fillWidth: true
        // Grows with the description text (wraps to 2–3 lines when narrow).
        Layout.preferredHeight: Math.max(76, rowTextCol.implicitHeight + 28)
        radius: settingsPage.theme.radiusPanel
        color: rowCard.selected ? settingsPage.theme.selectedBg
                                : (rowMouse.containsMouse ? settingsPage.theme.hoverBg
                                                          : settingsPage.theme.cardColor)
        border.color: rowCard.selected ? settingsPage.theme.accent
                                       : (rowMouse.containsMouse ? settingsPage.theme.buttonBorder
                                                                 : settingsPage.theme.cardBorder)
        border.width: rowCard.selected ? 2 : 1
        opacity: rowCard.cardEnabled ? 1.0 : 0.45

        RowLayout {
            anchors.fill: parent
            anchors.margins: 14
            spacing: 14

            Rectangle {
                Layout.preferredWidth: 44; Layout.preferredHeight: 44; radius: 12
                color: rowCard.selected ? settingsPage.theme.accent : settingsPage.theme.hoverBg
                Text {
                    anchors.centerIn: parent
                    text: rowCard.icon
                    color: rowCard.selected ? settingsPage.theme.onAccentColor : settingsPage.theme.accent
                    font.pointSize: 19
                    font.bold: true
                }
            }
            ColumnLayout {
                id: rowTextCol
                Layout.fillWidth: true
                spacing: 2
                Text {
                    text: rowCard.title
                    color: settingsPage.theme.textColor
                    font.pointSize: 15
                    font.bold: true
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Text {
                    text: rowCard.subtitle
                    color: settingsPage.theme.subTextColor
                    font.pointSize: 12
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
            }
            Rectangle {
                visible: rowCard.selected
                Layout.preferredWidth: 24; Layout.preferredHeight: 24; radius: 12
                color: settingsPage.theme.accent
                Text {
                    anchors.centerIn: parent
                    text: "✓"
                    color: settingsPage.theme.onAccentColor
                    font.pointSize: 13
                    font.bold: true
                }
            }
        }

        MouseArea {
            id: rowMouse
            anchors.fill: parent
            hoverEnabled: true
            enabled: rowCard.cardEnabled
            cursorShape: Qt.PointingHandCursor
            onClicked: rowCard.clicked()
        }
    }

    Rectangle {
        anchors.fill: parent
        color: settingsPage.theme.bgColor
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
            x: Math.max(22, (flick.width - Math.min(flick.width - 44, 880)) / 2)
            y: 22
            width: Math.min(flick.width - 44, 880)
            // Fill the viewport when the content is shorter (rail and
            // detail panes stretch; spacers keep the choices at the top).
            height: Math.max(implicitHeight, flick.height - 44)
            spacing: 18

            // Header: title block (no Back button — the sidebar is always
            // visible and navigates Home from any route).
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                ColumnLayout {
                    spacing: 0
                    Layout.fillWidth: true
                    Text {
                        text: qsTr("Settings")
                        color: settingsPage.theme.textColor
                        font.pointSize: 22
                        font.bold: true
                    }
                    Text {
                        text: qsTr("Appearance, tunnel engine and language")
                        color: settingsPage.theme.subTextColor
                        font.pointSize: 13
                    }
                }
            }

            // Two-pane body: category rail (start side) + detail stack.
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 16

                Rectangle {
                    Layout.preferredWidth: settingsPage.narrow ? 56 : 204
                    Layout.fillHeight: true
                    Layout.minimumHeight: 260
                    radius: settingsPage.theme.radiusPanel
                    color: settingsPage.theme.cardColor
                    border.color: settingsPage.theme.cardBorder
                    border.width: 1

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 6
                        NavButton {
                            theme: settingsPage.theme
                            icon: "◐"
                            label: qsTr("Appearance")
                            selected: settingsPage.section === 0
                            compact: settingsPage.narrow
                            iconPointSize: 24
                            onClicked: settingsPage.section = 0
                        }
                        NavButton {
                            theme: settingsPage.theme
                            icon: "⇄"
                            label: qsTr("Tunnel engine")
                            selected: settingsPage.section === 1
                            compact: settingsPage.narrow
                            iconPointSize: 22
                            onClicked: settingsPage.section = 1
                        }
                        NavButton {
                            theme: settingsPage.theme
                            icon: "文"
                            label: qsTr("Language")
                            selected: settingsPage.section === 2
                            compact: settingsPage.narrow
                            iconPointSize: 20
                            onClicked: settingsPage.section = 2
                        }
                        Item { Layout.fillHeight: true }
                    }
                }

                StackLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    currentIndex: settingsPage.section

                    // Appearance pane: theme preview cards.
                    ColumnLayout {
                        spacing: 12
                        Text {
                            text: qsTr("Appearance")
                            color: settingsPage.theme.textColor
                            font.pointSize: 17
                            font.bold: true
                        }
                        Text {
                            text: qsTr("Follow the system appearance, or pin light or dark.")
                            color: settingsPage.theme.subTextColor
                            font.pointSize: 12
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12
                            ChoiceCard { theme: settingsPage.theme
                                title: qsTr("System")
                                previewMode: 2
                                selected: settingsPage.appController.themeMode === "system"
                                onClicked: settingsPage.appController.setThemeMode("system")
                            }
                            ChoiceCard { theme: settingsPage.theme
                                title: qsTr("Light")
                                previewMode: 0
                                selected: settingsPage.appController.themeMode === "light"
                                onClicked: settingsPage.appController.setThemeMode("light")
                            }
                            ChoiceCard { theme: settingsPage.theme
                                title: qsTr("Dark")
                                previewMode: 1
                                selected: settingsPage.appController.themeMode === "dark"
                                onClicked: settingsPage.appController.setThemeMode("dark")
                            }
                        }
                        Item { Layout.fillHeight: true }
                    }

                    // Tunnel engine pane: descriptive choice rows.
                    ColumnLayout {
                        spacing: 12
                        Text {
                            text: qsTr("Tunnel engine")
                            color: settingsPage.theme.textColor
                            font.pointSize: 17
                            font.bold: true
                        }
                        Text {
                            text: qsTr("Engine that carries traffic in TUN mode.")
                            color: settingsPage.theme.subTextColor
                            font.pointSize: 12
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                        }
                        ChoiceRow { theme: settingsPage.theme
                            visible: Qt.platform.os !== "windows" // no tun2proxy TUN on Windows: hide the row entirely
                            icon: "t2"
                            title: "tun2proxy"
                            subtitle: qsTr("Lightweight — restarts when Psiphon toggles.")
                            selected: settingsPage.appController.tunEngine === "tun2proxy"
                            onClicked: settingsPage.appController.setTunEngine("tun2proxy")
                        }
                        ChoiceRow { theme: settingsPage.theme
                            icon: "sb"
                            title: "sing-box"
                            subtitle: qsTr("Runtime selector — Psiphon toggles without restarting it.")
                            selected: settingsPage.appController.tunEngine === "singbox"
                            onClicked: settingsPage.appController.setTunEngine("singbox")
                        }
                        ChoiceRow { theme: settingsPage.theme
                            icon: "xr"
                            title: "Xray"
                            subtitle: qsTr("Xray TUN inbound — restarts when Psiphon toggles.")
                            selected: settingsPage.appController.tunEngine === "xray"
                            onClicked: settingsPage.appController.setTunEngine("xray")
                        }
                        Item { Layout.fillHeight: true }
                    }

                    // Language pane: native-language tiles.
                    ColumnLayout {
                        spacing: 12
                        Text {
                            text: qsTr("Language")
                            color: settingsPage.theme.textColor
                            font.pointSize: 17
                            font.bold: true
                        }
                        Text {
                            text: qsTr("Interface language. Changes apply immediately.")
                            color: settingsPage.theme.subTextColor
                            font.pointSize: 12
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12
                            ChoiceCard { theme: settingsPage.theme
                                title: qsTr("Persian")
                                subtitle: "پارسی"
                                glyph: "پا"
                                previewMode: 3
                                selected: settingsPage.appController.language === "fa"
                                onClicked: settingsPage.appController.setLanguageByCode("fa")
                            }
                            ChoiceCard { theme: settingsPage.theme
                                title: qsTr("English")
                                subtitle: "English"
                                glyph: "En"
                                previewMode: 3
                                selected: settingsPage.appController.language === "en"
                                onClicked: settingsPage.appController.setLanguageByCode("en")
                            }
                        }
                        Item { Layout.fillHeight: true }
                    }
                }
            }
        }
    }
}
