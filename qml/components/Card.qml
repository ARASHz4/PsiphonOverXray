pragma ComponentBehavior: Bound

import QtQuick

Rectangle {
    required property Theme theme
    radius: 16
    color: theme.cardColor
    border.color: theme.cardBorder
    border.width: 1
}
