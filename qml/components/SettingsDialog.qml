pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

// Settings: label-left / control-right rows inside a themed dialog.
ThemedDialog {
    id: dlg
    title: qsTr("Settings")
    dialWidth: 520
    RowLayout {
        Layout.fillWidth: true
        spacing: 10
        Text {
            text: qsTr("Appearance")
            color: dlg.theme.textColor
            font.pointSize: 13
            font.bold: true
            Layout.fillWidth: true
        }
        PButton { theme: dlg.theme
            text: qsTr("System")
            primary: dlg.appController.themeMode === "system"
            onClicked: dlg.appController.setThemeMode("system")
        }
        PButton { theme: dlg.theme
            text: qsTr("Light")
            primary: dlg.appController.themeMode === "light"
            onClicked: dlg.appController.setThemeMode("light")
        }
        PButton { theme: dlg.theme
            text: qsTr("Dark")
            primary: dlg.appController.themeMode === "dark"
            onClicked: dlg.appController.setThemeMode("dark")
        }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 10
        Text {
            text: qsTr("Tunnel engine")
            color: dlg.theme.textColor
            font.pointSize: 13
            font.bold: true
            Layout.fillWidth: true
        }
        PButton { theme: dlg.theme
            text: "tun2proxy"
            enabled: Qt.platform.os !== "windows" // no tun2proxy TUN on Windows
            primary: dlg.appController.tunEngine === "tun2proxy"
            onClicked: dlg.appController.setTunEngine("tun2proxy")
        }
        PButton { theme: dlg.theme
            text: "sing-box"
            primary: dlg.appController.tunEngine === "singbox"
            onClicked: dlg.appController.setTunEngine("singbox")
        }
        PButton { theme: dlg.theme
            text: "Xray"
            primary: dlg.appController.tunEngine === "xray"
            onClicked: dlg.appController.setTunEngine("xray")
        }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 10
        Text {
            text: qsTr("Language")
            color: dlg.theme.textColor
            font.pointSize: 13
            font.bold: true
            Layout.fillWidth: true
        }
        PButton { theme: dlg.theme
            text: qsTr("Persian")
            primary: dlg.appController.language === "fa"
            onClicked: dlg.appController.setLanguageByCode("fa")
        }
        PButton { theme: dlg.theme
            text: qsTr("English")
            primary: dlg.appController.language === "en"
            onClicked: dlg.appController.setLanguageByCode("en")
        }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 10
        Item { Layout.fillWidth: true }
        PButton { theme: dlg.theme
            text: qsTr("Close")
            primary: true
            onClicked: dlg.close()
        }
    }
}
