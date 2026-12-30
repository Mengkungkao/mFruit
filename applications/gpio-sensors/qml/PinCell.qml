// One pin in the header: its name and its number, and a mark in the middle,
// beside the pin across from it. The mark is a disc when the pin is on, a ring
// when it is off, and a square on its corner when something else has it; it is
// in the accent colour when this app has it.
import QtQuick
import QtQuick.Templates as T
import MFruit

T.AbstractButton {
    id: cell

    required property int number
    required property string name
    required property string pinState
    required property int level
    required property string usedAs
    required property real value
    // On the left of the header: the mark is at its right edge.
    readonly property bool leftSide: number % 2 === 1
    property bool chosen: false
    // The header has the keyboard.
    property bool focused: false
    readonly property bool mine: pinState === "mine"
    readonly property bool locked: pinState === "locked"
    readonly property bool pin: mine || locked || pinState === "free"

    objectName: "pin" + number
    implicitWidth: 150
    implicitHeight: 28
    focusPolicy: Qt.NoFocus
    text: name

    Accessible.role: Accessible.RadioButton
    Accessible.checked: chosen
    Accessible.name: "Pin " + number + ", " + name
                     + (locked ? ", in use" : !pin || level < 0 ? "" : level === 1 ? ", on" : ", off")
                     + (mine ? ", used here" : "")

    background: Rectangle {
        anchors.fill: parent
        anchors.margins: 1
        radius: Theme.radius.control
        color: cell.chosen ? Theme.color.selection : cell.down ? Theme.color.highlight : "transparent"
        border.width: cell.chosen && cell.focused ? 2 : 0
        border.color: Theme.color.focusRing
    }

    contentItem: Item {
        Label {
            anchors.verticalCenter: parent.verticalCenter
            x: cell.leftSide ? 0 : parent.width - width
            width: parent.width - 62
            leftPadding: Theme.space.xs
            rightPadding: Theme.space.xs
            horizontalAlignment: cell.leftSide ? Text.AlignRight : Text.AlignLeft
            textStyle: Theme.type.subheadline
            emphasized: cell.mine
            color: cell.pin && !cell.locked ? Theme.color.label : Theme.color.secondaryLabel
            text: cell.name
        }
        Label {
            anchors.verticalCenter: parent.verticalCenter
            x: cell.leftSide ? parent.width - 58 : 34
            width: 24
            horizontalAlignment: cell.leftSide ? Text.AlignRight : Text.AlignLeft
            textStyle: Theme.type.caption1
            color: Theme.color.tertiaryLabel
            text: cell.number
        }

        Item {
            anchors.verticalCenter: parent.verticalCenter
            x: cell.leftSide ? parent.width - width - Theme.space.xs : Theme.space.xs
            width: 16
            height: 16

            // Power and ground.
            Rectangle {
                anchors.centerIn: parent
                width: 10
                height: 10
                radius: 5
                visible: cell.pinState === "power" || cell.pinState === "ground"
                color: cell.pinState === "power" ? Theme.color.red : Theme.color.gray
            }
            // Something else has it.
            Rectangle {
                anchors.centerIn: parent
                width: 9
                height: 9
                visible: cell.locked
                rotation: 45
                antialiasing: true
                color: Theme.color.tertiaryLabel
            }
            // On or off; PWM is as full as it is on.
            Rectangle {
                anchors.fill: parent
                radius: 8
                visible: !cell.locked && cell.pinState !== "power" && cell.pinState !== "ground"
                color: "transparent"
                border.width: 2
                border.color: cell.mine ? Theme.color.accent : Theme.color.tertiaryLabel

                Rectangle {
                    anchors.fill: parent
                    radius: 8
                    color: parent.border.color
                    opacity: cell.usedAs === "pwm" ? cell.value : cell.level === 1 ? 1 : 0
                }
            }
        }
    }
}
