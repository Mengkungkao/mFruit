// A row with a slider that goes through a few steps, each a value of a
// setting, with words for its ends:
//
//     StepRow { text: "Key Repeat"; steps: [120, 60, 30]; value: 60; startText: "Slow"; endText: "Fast"
//               onChosen: value => choices.repeatInterval = value }
//
// The steps may go up or down. A value between two of them shows at the
// nearer one. chosen says what the person put it at once they let go, as the
// compositor reads its files again for each; or, with live, at each step on
// the way, for what can be seen to follow.
import QtQuick
import MFruit

FocusScope {
    id: row

    property string text: ""
    property list<real> steps
    property real value: 0
    property string startText: ""
    property string endText: ""
    property bool live: false
    readonly property int step: nearest(value)
    readonly property alias slider: slider
    // Where it is in its column, for the line under it and the highlight.
    readonly property bool first: Positioner.isFirstItem
    readonly property bool last: Positioner.isLastItem

    signal chosen(real value)
    // Alt+Left, which goes back everywhere, would move the slider.
    signal back()

    function nearest(value: real): int {
        let best = 0;
        for (let i = 1; i < steps.length; ++i) {
            if (Math.abs(steps[i] - value) < Math.abs(steps[best] - value))
                best = i;
        }
        return best;
    }

    implicitWidth: 320
    implicitHeight: column.height + 2 * Theme.space.xs
    opacity: enabled ? 1 : 0.4

    Column {
        id: column

        x: Theme.space.md
        y: Theme.space.sm
        width: parent.width - 2 * x

        Label {
            width: parent.width
            wrapMode: Text.Wrap
            text: row.text
        }
        Item {
            width: parent.width
            height: slider.height

            Label {
                id: start

                anchors.verticalCenter: parent.verticalCenter
                textStyle: Theme.type.footnote
                color: Theme.color.secondaryLabel
                text: row.startText
            }
            Slider {
                id: slider
                objectName: "stepSlider"

                function keep() {
                    if ((row.live || !pressed) && Math.round(value) !== row.step)
                        row.chosen(row.steps[Math.round(value)]);
                }

                anchors.left: start.right
                anchors.right: end.left
                anchors.leftMargin: Theme.space.sm
                anchors.rightMargin: Theme.space.sm
                focus: true
                focusPolicy: Qt.StrongFocus
                from: 0
                to: row.steps.length - 1
                stepSize: 1
                snapMode: Slider.SnapAlways
                Accessible.name: row.text
                onMoved: keep()
                onPressedChanged: keep()
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Left && (event.modifiers & Qt.AltModifier)) {
                        event.accepted = true;
                        row.back();
                    }
                }

                Binding on value {
                    value: row.step
                    when: !slider.pressed
                    restoreMode: Binding.RestoreNone
                }
            }
            Label {
                id: end

                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                textStyle: Theme.type.footnote
                color: Theme.color.secondaryLabel
                text: row.endText
            }
        }
    }

    Rectangle {
        x: Theme.space.md
        y: row.height - height
        width: row.width - x
        height: 1
        visible: !row.last
        color: Theme.color.separator
    }
}
