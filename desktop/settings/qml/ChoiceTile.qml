// One of the choices in a ChoiceGrid, of which one is in use (checked): what
// it looks like goes in contentItem. A tap, Space or Enter is clicked.
//
//     ChoiceTile { text: "Dark"; checked: look.dark; onClicked: look.setDark(true); contentItem: ... }
import QtQuick
import QtQuick.Templates as T
import MFruit

T.AbstractButton {
    id: tile

    // Of the ring around the one the keyboard is on.
    property real focusRadius: Theme.radius.control

    implicitWidth: implicitContentWidth
    implicitHeight: implicitContentHeight
    // The grid takes Tab, and gives the keyboard to one of its tiles.
    focusPolicy: Qt.NoFocus
    opacity: !enabled ? 0.4 : down ? 0.7 : 1

    Accessible.role: Accessible.RadioButton
    Accessible.name: text
    Accessible.checkable: true
    Accessible.checked: checked
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    background: Item {
        Rectangle {
            anchors.fill: parent
            anchors.margins: -Theme.space.xs
            radius: tile.focusRadius
            color: "transparent"
            border.width: 2
            border.color: Theme.color.focusRing
            visible: tile.visualFocus
        }
    }
}
