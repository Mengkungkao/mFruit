// A line to press under the password or the passcode, which changes to the
// other one. It takes no focus with the mouse or a finger.
import QtQuick
import QtQuick.Templates as T
import MFruit

T.AbstractButton {
    id: link

    implicitWidth: contentItem.implicitWidth + 2 * Theme.space.md
    implicitHeight: Theme.space.touchTarget
    focusPolicy: Qt.TabFocus
    Accessible.name: text
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    contentItem: Label {
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        textStyle: Theme.type.callout
        color: link.pressed ? Theme.color.secondaryLabel : Theme.color.label
        text: link.text
    }
    background: Rectangle {
        radius: height / 2
        color: link.hovered || link.visualFocus ? Theme.color.tertiaryFill : "transparent"
        border.width: link.visualFocus ? 2 : 0
        border.color: Theme.color.focusRing
    }
}
