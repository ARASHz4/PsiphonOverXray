pragma ComponentBehavior: Bound

import QtQuick

// Themed on/off switch (pill track + knob). The knob x is computed
// manually because LayoutMirroring does not mirror x-coordinate
// positioning: it XORs the checked state with the RTL direction.
Item {
    id: sw
    required property Theme theme
    required property bool checked
    required property bool rtl
    signal toggled()

    implicitWidth: 54
    implicitHeight: 30

    Rectangle {
        anchors.fill: parent
        radius: 15
        color: sw.checked
               ? (swMouse.containsMouse ? "#3b82f6" : "#2563eb")
               : (sw.theme.darkMode ? (swMouse.containsMouse ? "#4b5563" : "#374151")
                                     : (swMouse.containsMouse ? "#9ca3af" : "#d1d5db"))
        Rectangle {
            width: 24
            height: 24
            radius: 12
            y: 3
            x: (sw.checked !== sw.rtl) ? sw.width - 27 : 3
            color: "white"
            Behavior on x { NumberAnimation { duration: 160 } }
        }
    }
    MouseArea {
        id: swMouse
        anchors.fill: parent
        hoverEnabled: true
        enabled: sw.enabled
        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: sw.toggled()
    }
}
