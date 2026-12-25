// A row with a slider, for how loud something is, on a GroupedList's card:
//
//     SliderRow { text: "Volume"; level: sound.volume; onMoved: value => sound.setVolume(value) }
//
// level is where it is, from 0 to 1. The slider shows it, except while it is
// being dragged; moved says where the person puts it. The arrow keys move it
// by 5%.
import QtQuick
import MFruit

FocusScope {
    id: row

    // For screen readers.
    property string text: ""
    property real level: 0
    property alias sliderName: slider.objectName
    // Where it is in its column, for the line under it.
    readonly property bool last: Positioner.isLastItem

    signal moved(real value)
    // Alt+Left, which goes back everywhere, would move the slider.
    signal back()

    implicitWidth: 320
    implicitHeight: Theme.space.touchTarget + Theme.space.xs

    Slider {
        id: slider

        anchors.fill: parent
        anchors.leftMargin: Theme.space.md
        anchors.rightMargin: Theme.space.md
        focus: true
        focusPolicy: Qt.StrongFocus
        from: 0
        to: 1
        stepSize: 0.05
        startGlyph: "speakerLow"
        endGlyph: "speaker"
        Accessible.name: row.text
        onMoved: row.moved(value)
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Left && (event.modifiers & Qt.AltModifier)) {
                event.accepted = true;
                row.back();
            }
        }

        Binding on value {
            value: Math.min(1, row.level)
            when: !slider.pressed
            restoreMode: Binding.RestoreNone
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
