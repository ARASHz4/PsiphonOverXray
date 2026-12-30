pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

// Menu item in app-theme colors with RTL-aware alignment. The stock Basic
// MenuItem colors its label from the system palette (windowText): with the
// app in dark theme but macOS still in light appearance that made labels
// dark-on-dark inside our themed menu backgrounds — the item looked
// empty/absent. Text is right-aligned when `rtl` is set (Persian UI).
MenuItem {
    id: item
    required property Theme theme
    property bool rtl: false

    // Comfortable horizontal breathing room around the label (the Basic
    // default is only 6px per side); the menu's fitted width grows with it.
    leftPadding: 14
    rightPadding: 14

    contentItem: Text {
        text: item.text
        font: item.font
        // Null-guarded like ThemedMenu: evaluated once before the creator's
        // `theme` assignment lands, then re-evaluated with the real theme.
        color: item.theme ? (item.highlighted ? item.theme.onAccentColor : item.theme.textColor)
                          : "#000000"
        horizontalAlignment: item.rtl ? Text.AlignRight : Text.AlignLeft
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        radius: 4
        color: item.theme && item.highlighted ? item.theme.accent : "transparent"
    }
}
