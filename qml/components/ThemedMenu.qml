pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

// Menu shell in app-theme colors (pair with ThemedMenuItem children).
// Width: the Basic style sizes a menu from its background implicitWidth
// (its ListView content reports 0), so a fixed background minimum alone
// makes every menu the same wide width. Instead the background carries
// only a small floor and onAboutToShow fits the menu width to the widest
// item. Call sites that anchor the menu (cursor/button) should reposition
// in their own onAboutToShow — connected after this internal handler, so
// `width` is already fitted by then.
Menu {
    id: menu
    required property Theme theme

    function widestItemWidth() {
        var best = 0;
        function visit(obj) {
            for (let i = 0; i < obj.children.length; i++) {
                let c = obj.children[i];
                if (c.checkable !== undefined && c.text !== undefined && c.implicitWidth > best)
                    best = c.implicitWidth;
                visit(c);
            }
        }
        if (menu.contentItem)
            visit(menu.contentItem);
        return best;
    }

    function fitWidth() {
        var w = widestItemWidth();
        if (w > 0)
            width = Math.ceil(w + menu.leftPadding + menu.rightPadding);
    }

    onAboutToShow: menu.fitWidth()

    // Null-guards: Popup instantiates its background/items before the
    // creator's `theme` assignment lands, so these bindings evaluate once
    // with theme === null (then re-evaluate correctly once it is set).
    // implicitWidth/Height are still load-bearing as the pre-fit floor:
    // without them the menu collapses to width 0 and is invisible even
    // though it "opens".
    background: Rectangle {
        implicitWidth: 120
        implicitHeight: 40
        radius: 6
        color: menu.theme ? menu.theme.cardColor : "#ffffff"
        border.color: menu.theme ? menu.theme.cardBorder : "#cccccc"
        border.width: 1
    }
}
