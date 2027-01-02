// What the buttons and the levels of Control Centre stand on, over its card:
// a little of the card shows through.
import QtQuick
import MFruit

Rectangle {
    radius: Theme.radius.panel
    color: Qt.alpha(Theme.color.tertiaryBackground, 0.78)
    border.width: 1
    border.color: Theme.highContrast ? Theme.color.separator : Qt.alpha(Theme.color.separator, 0.12)
}
