pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

// Menu shell in app-theme colors (pair with ThemedMenuItem children).
// Positioning/origin is the call site's job: menus open with open() at
// their x/y relative to their parent item; under RTL the call site
// offsets x by -implicitWidth so the menu grows leftwards from the
// anchor/cursor instead of rightwards.
Menu {
    id: menu
    required property Theme theme

    // Null-guards: Popup instantiates its background/items before the
    // creator's `theme` assignment lands, so these bindings evaluate once
    // with theme === null (then re-evaluate correctly once it is set).
    // implicitWidth/Height are load-bearing: the Basic style menu sizes
    // itself from its background (200x40), and the ListView content item
    // reports implicitWidth 0 — without them the menu collapses to width 0
    // and is invisible even though it "opens".
    background: Rectangle {
        implicitWidth: 220
        implicitHeight: 40
        radius: 6
        color: menu.theme ? menu.theme.cardColor : "#ffffff"
        border.color: menu.theme ? menu.theme.cardBorder : "#cccccc"
        border.width: 1
    }
}
