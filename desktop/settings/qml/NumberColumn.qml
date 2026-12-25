// A number to set with a button above and one below it, for the parts of a
// date or a time:
//
//     NumberColumn { text: "Minute"; value: sheet.minute; to: 59; onMoved: value => sheet.minute = value }
//
// Up and Down do the same as the buttons, and so does the wheel; a button
// held down goes on. Past an end it starts at the other, if it wraps. The
// number is shown as shown says, two digits unless told otherwise.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import MFruit

FocusScope {
    id: column

    // What it is, for screen readers.
    property string text: ""
    property int value: 0
    property int from: 0
    property int to: 59
    property bool wraps: true
    property string shown: String(value).padStart(2, "0")

    signal moved(int value)

    function step(by) {
        const next = value + by;
        if (next > to || next < from) {
            if (wraps)
                moved(next > to ? from : to);
        } else {
            moved(next);
        }
    }

    implicitWidth: 84
    implicitHeight: more.height + number.height + less.height
    activeFocusOnTab: true

    Accessible.role: Accessible.SpinBox
    Accessible.name: text
    Accessible.description: shown
    Accessible.focusable: true

    Keys.onUpPressed: step(1)
    Keys.onDownPressed: step(-1)

    component StepButton: T.AbstractButton {
        id: button

        property bool up: false

        width: column.width
        height: Theme.space.touchTarget
        autoRepeat: true
        focusPolicy: Qt.NoFocus
        Accessible.name: (up ? "Later: " : "Earlier: ") + column.text
        onClicked: {
            column.forceActiveFocus();
            column.step(up ? 1 : -1);
        }

        contentItem: Item {
            Glyph {
                anchors.centerIn: parent
                name: "chevronDown"
                rotation: button.up ? 180 : 0
                size: 22
                weight: 2.4
                color: Theme.color.accent
                opacity: button.down ? 0.4 : 1
            }
        }
    }

    StepButton {
        id: more
        objectName: "more"

        up: true
    }

    Rectangle {
        id: number

        anchors.top: more.bottom
        width: parent.width
        height: 52
        radius: Theme.radius.control
        color: Theme.color.tertiaryFill
        border.width: column.activeFocus ? 2 : 0
        border.color: Theme.color.focusRing

        Label {
            anchors.centerIn: parent
            textStyle: Theme.type.title2
            text: column.shown
        }

        TapHandler {
            onTapped: column.forceActiveFocus()
        }
        WheelHandler {
            onWheel: event => column.step(event.angleDelta.y > 0 ? 1 : -1)
        }
    }

    StepButton {
        id: less
        objectName: "less"

        anchors.top: number.bottom
    }
}
