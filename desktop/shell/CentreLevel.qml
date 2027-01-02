// A level of Control Centre, such as the volume: its name over a wide track
// that fills with the accent from the left to the knob.
//
//     CentreLevel { title: "Sound"; glyph: "speaker"; source: volume; onMoved: setVolume(value) }
//
// A press on the track moves the knob there and a drag takes it along, the
// arrow keys move it by a tenth, and it says moved. While it is dragged it
// does not follow its source. A tap on the glyph, or Space, says glyphTapped
// (Control Centre mutes the volume with it). What is put in it stands at its
// right end.
import QtQuick
import MFruit

Item {
    id: level

    property string title: ""
    property string glyph: ""
    // From 0 to 1, as the source says and as it shows.
    property real source: 0
    property real value: 0
    readonly property bool dragging: track.pressed
    default property alias trailing: end.data

    signal moved
    signal glyphTapped

    function setValue(wanted: real) {
        const clamped = Math.max(0, Math.min(1, wanted));
        if (clamped === value)
            return;
        value = clamped;
        moved();
    }

    activeFocusOnTab: true
    opacity: enabled ? 1 : 0.45

    Accessible.role: Accessible.Slider
    Accessible.name: title
    Accessible.onPressAction: glyphTapped()
    Accessible.onIncreaseAction: setValue(value + 0.1)
    Accessible.onDecreaseAction: setValue(value - 0.1)
    Keys.onSpacePressed: glyphTapped()
    Keys.onUpPressed: setValue(value + 0.1)
    Keys.onRightPressed: setValue(value + 0.1)
    Keys.onDownPressed: setValue(value - 0.1)
    Keys.onLeftPressed: setValue(value - 0.1)

    Binding {
        target: level
        property: "value"
        value: level.source
        when: !level.dragging
        restoreMode: Binding.RestoreNone
    }

    CentreSurface {
        anchors.fill: parent
    }
    Rectangle {
        anchors.fill: parent
        radius: Theme.radius.panel
        color: "transparent"
        border.width: 2
        border.color: Theme.color.focusRing
        visible: level.activeFocus
    }

    Label {
        id: name

        x: Theme.space.md
        y: (level.height - height - Theme.space.xxs - groove.height) / 2
        width: end.x - x
        textStyle: Theme.type.subheadline
        emphasized: true
        elide: Text.ElideRight
        text: level.title
    }

    Glyph {
        id: icon

        x: Theme.space.md
        y: groove.y + (groove.height - height) / 2
        name: level.glyph
        size: 20
    }
    Rectangle {
        id: groove
        objectName: "track"

        x: icon.x + icon.width + Theme.space.xs
        y: name.y + name.height + Theme.space.xxs
        width: end.x - x - (end.width > 0 ? Theme.space.sm : 0)
        height: 26
        radius: height / 2
        color: Theme.color.fill

        Rectangle {
            objectName: "level"
            width: knob.x + knob.width
            height: parent.height
            radius: parent.radius
            color: Theme.color.accent
            visible: level.value > 0
        }
        Rectangle {
            id: knob
            objectName: "knob"

            x: level.value * (groove.width - width)
            width: parent.height
            height: width
            radius: width / 2
            color: "#ffffff"
            border.width: 1
            border.color: Theme.color.shadow
        }
    }

    // As tall as a finger, and a little past both ends of the track.
    MouseArea {
        id: track

        function follow(x: real) {
            level.setValue((x + track.x - groove.x - knob.width / 2) / (groove.width - knob.width));
        }

        x: groove.x - Theme.space.xxs
        y: groove.y + (groove.height - height) / 2
        width: groove.width + 2 * Theme.space.xxs
        height: Math.min(Theme.space.touchTarget, 2 * (level.height - groove.y) - groove.height)
        preventStealing: true
        onPressed: mouse => follow(mouse.x)
        onPositionChanged: mouse => follow(mouse.x)
    }
    MouseArea {
        objectName: "glyphArea"
        y: icon.y + (icon.height - height) / 2
        width: track.x
        height: track.height
        onClicked: level.glyphTapped()
    }

    Item {
        id: end

        x: level.width - width - Theme.space.sm
        width: childrenRect.width
        height: level.height
    }
}
