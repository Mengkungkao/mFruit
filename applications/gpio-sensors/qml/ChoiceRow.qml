// A row to choose one of a few things, or a number, a step at a time:
//
//     ChoiceRow { text: "Turn on"; value: "GPIO17"; onStepped: by => ... }
import QtQuick
import QtQuick.Templates as T
import MFruit

Item {
    id: row

    property string text: ""
    property string value: ""
    // Whether there is something before it, and after it.
    property bool less: true
    property bool more: true

    // -1 or 1.
    signal stepped(int by)

    implicitHeight: Theme.space.touchTarget
    opacity: enabled ? 1 : 0.4

    component Step: T.AbstractButton {
        id: step

        required property string glyph

        anchors.verticalCenter: parent.verticalCenter
        width: 36
        height: 32
        focusPolicy: Qt.TabFocus
        // Held, it goes on.
        autoRepeat: true
        opacity: enabled ? 1 : 0.4
        Accessible.role: Accessible.Button

        background: Rectangle {
            radius: Theme.radius.control
            color: step.down ? Theme.color.fill : Theme.color.tertiaryFill
            border.width: step.visualFocus ? 2 : 0
            border.color: Theme.color.focusRing
        }
        contentItem: Item {
            Glyph {
                anchors.centerIn: parent
                name: step.glyph
                size: 16
                color: Theme.color.accent
            }
        }
    }

    Label {
        anchors.verticalCenter: parent.verticalCenter
        x: Theme.space.md
        width: before.x - x - Theme.space.xs
        elide: Text.ElideRight
        text: row.text
    }
    Step {
        id: before
        objectName: row.objectName + "Less"

        x: row.width - Theme.space.md - 2 * width - chosen.width
        glyph: "chevronLeft"
        enabled: row.less
        Accessible.name: row.text + ", before " + row.value
        onClicked: row.stepped(-1)
    }
    Label {
        id: chosen

        anchors.verticalCenter: parent.verticalCenter
        anchors.left: before.right
        width: 148
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
        text: row.value
    }
    Step {
        objectName: row.objectName + "More"

        anchors.left: chosen.right
        glyph: "chevronRight"
        enabled: row.more
        Accessible.name: row.text + ", after " + row.value
        onClicked: row.stepped(1)
    }

    Rectangle {
        anchors.bottom: parent.bottom
        x: Theme.space.md
        width: parent.width - x
        height: 1
        color: Theme.color.separator
    }
}
