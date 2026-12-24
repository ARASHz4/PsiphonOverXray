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
            primary: appController.themeMode === "system"
            onClicked: appController.setThemeMode("system")
        }
        PButton { theme: dlg.theme
            text: qsTr("Light")
            primary: appController.themeMode === "light"
            onClicked: appController.setThemeMode("light")
        }
        PButton { theme: dlg.theme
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
            color: dlg.theme.textColor
            font.pointSize: 13
            font.bold: true
            Layout.fillWidth: true
        }
        PButton { theme: dlg.theme
            text: "tun2proxy"
            enabled: Qt.platform.os !== "windows" // no tun2proxy TUN on Windows
            primary: appController.tunEngine === "tun2proxy"
            onClicked: appController.setTunEngine("tun2proxy")
        }
        PButton { theme: dlg.theme
            text: "sing-box"
            primary: appController.tunEngine === "singbox"
            onClicked: appController.setTunEngine("singbox")
        }
        PButton { theme: dlg.theme
            text: "Xray"
            primary: appController.tunEngine === "xray"
            onClicked: appController.setTunEngine("xray")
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
            primary: appController.language === "fa"
            onClicked: appController.setLanguageByCode("fa")
        }
        PButton { theme: dlg.theme
            text: qsTr("English")
            primary: appController.language === "en"
            onClicked: appController.setLanguageByCode("en")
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
