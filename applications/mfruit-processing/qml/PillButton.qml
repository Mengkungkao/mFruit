// A button in the shape of a pill, as in mFruit Store; danger is for the one
// that can lose work.
import QtQuick
import QtQuick.Templates as T
import MFruit

T.AbstractButton {
    id: button

    property bool danger: false

    implicitWidth: Math.max(96, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: 36
    leftPadding: Theme.space.lg
    rightPadding: Theme.space.lg
    focusPolicy: Qt.TabFocus
    opacity: enabled ? 1 : 0.4

    Accessible.role: Accessible.Button
    Accessible.name: text

    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    contentItem: Label {
        textStyle: Theme.type.body
        emphasized: true
        horizontalAlignment: Text.AlignHCenter
        color: button.danger ? Theme.color.danger : Theme.color.accent
        text: button.text
    }

    background: Rectangle {
        radius: Theme.radius.pill
        color: button.down ? Theme.color.fill : Theme.color.tertiaryFill
        border.width: button.visualFocus ? 2 : 0
        border.color: Theme.color.focusRing
    }
}
