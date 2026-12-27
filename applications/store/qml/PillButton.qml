// A button in the shape of a pill, for the one thing to do on a page; plain
// for the other things.
//
//     PillButton { text: "Install"; onClicked: software.install() }
//     PillButton { text: "Open"; plain: true; onClicked: store.open(app.id) }
import QtQuick
import QtQuick.Templates as T
import MFruit

T.AbstractButton {
    id: button

    property bool plain: false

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
        color: button.plain ? Theme.color.accent : Theme.color.accentLabel
        text: button.text
    }

    background: Item {
        Rectangle {
            anchors.fill: parent
            radius: Theme.radius.pill
            color: button.plain ? Theme.color.tertiaryFill : Theme.color.accent

            Rectangle {
                anchors.fill: parent
                radius: Theme.radius.pill
                visible: button.down
                color: Theme.color.highlight
            }
        }
        Rectangle {
            anchors.fill: parent
            anchors.margins: -3
            radius: Theme.radius.pill
            visible: button.visualFocus
            color: "transparent"
            border.width: 2
            border.color: Theme.color.focusRing
        }
    }
}
