// A tile of Control Centre, on the regular material. Three kinds:
//
//     ControlCentreTile { glyph: "moon"; checked: dnd.on; onToggled: dnd.on = checked }
//     ControlCentreTile { kind: ControlCentreTile.Wide; glyph: "wifi"; title: "Wi-Fi"; subtitle: "Home"; checked: true }
//     ControlCentreTile { kind: ControlCentreTile.Slider; glyph: "speaker"; value: 0.6; onMoved: volume = value }
//
// Button (72 by 72) and Wide (156 by 72) are switches: a tap or Space flips
// checked and emits toggled; when on, the glyph sits on the accent. Slider
// (72 by 156) is a level from 0 to 1 that fills from the bottom: dragging
// moves it by the distance dragged, the arrow keys by a tenth, and it emits
// moved; dragging is true meanwhile. A tap on a slider's glyph, or Space,
// emits glyphTapped (Control Centre mutes the volume with it). Over the
// cached blurred wallpaper, give it the backdrop and its position in it, as
// for MaterialRect.
import QtQuick

Item {
    id: tile

    enum Kind {
        Button,
        Wide,
        Slider
    }

    property int kind: ControlCentreTile.Button
    property string glyph: ""
    property string title: ""
    property string subtitle: ""
    property bool checked: false
    property real value: 0
    property Item backdrop: null
    property point backdropOffset: Qt.point(0, 0)
    readonly property bool isSlider: kind === ControlCentreTile.Slider
    readonly property int unit: 72
    // A slider is being dragged: whoever sets value from elsewhere waits.
    readonly property bool dragging: drag.active

    signal toggled
    signal moved
    signal glyphTapped

    function toggle() {
        checked = !checked;
        toggled();
    }

    // The switch, or a slider's glyph.
    function activate() {
        if (isSlider)
            glyphTapped();
        else
            toggle();
    }

    function step(by) {
        if (isSlider)
            setValue(value + by);
    }

    // Sets the level as the user does: clamped to 0..1, and moved emitted.
    function setValue(v) {
        const clamped = Math.max(0, Math.min(1, v));
        if (clamped === value)
            return;
        value = clamped;
        moved();
    }

    implicitWidth: kind === ControlCentreTile.Wide ? 2 * unit + Theme.space.sm : unit
    implicitHeight: isSlider ? 2 * unit + Theme.space.sm : unit
    activeFocusOnTab: true

    Accessible.role: isSlider ? Accessible.Slider : Accessible.CheckBox
    Accessible.name: title !== "" ? title : glyph
    Accessible.checkable: !isSlider
    Accessible.checked: checked
    // What a tap, Space and the arrow keys do, for a screen reader.
    Accessible.onPressAction: activate()
    Accessible.onToggleAction: activate()
    Accessible.onIncreaseAction: step(0.1)
    Accessible.onDecreaseAction: step(-0.1)

    Keys.onSpacePressed: activate()
    Keys.onUpPressed: step(0.1)
    Keys.onDownPressed: step(-0.1)

    MaterialRect {
        anchors.fill: parent
        radius: Theme.radius.panel
        material: Theme.material.regular
        backdrop: tile.backdrop
        backdropOffset: Qt.point(tile.backdropOffset.x, tile.backdropOffset.y)
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: -3
        radius: Theme.radius.panel + 3
        color: "transparent"
        border.width: 2
        border.color: Theme.color.focusRing
        visible: tile.activeFocus
    }

    // Button and Wide: the glyph on a circle, on the accent when checked.
    Rectangle {
        id: circle

        visible: !tile.isSlider
        width: tile.kind === ControlCentreTile.Button ? 48 : 44
        height: width
        x: tile.kind === ControlCentreTile.Button ? (tile.width - width) / 2 : Theme.space.sm + 2
        y: (tile.height - height) / 2
        radius: Theme.radius.pill
        color: tile.checked ? Theme.color.accent : Theme.color.fill

        Behavior on color {
            ColorAnimation {
                duration: Theme.motion.fade
            }
        }

        Glyph {
            anchors.centerIn: parent
            name: tile.glyph
            size: 24
            color: tile.checked ? Theme.color.accentLabel : Theme.color.label
        }
    }

    Column {
        visible: tile.kind === ControlCentreTile.Wide
        x: circle.x + circle.width + Theme.space.sm
        width: tile.width - x - Theme.space.sm
        anchors.verticalCenter: parent.verticalCenter

        Label {
            width: parent.width
            textStyle: Theme.type.subheadline
            emphasized: true
            elide: Text.ElideRight
            text: tile.title
        }
        Label {
            width: parent.width
            visible: tile.subtitle !== ""
            textStyle: Theme.type.footnote
            color: Theme.color.secondaryLabel
            elide: Text.ElideRight
            text: tile.subtitle
        }
    }

    // Slider: the level, from the bottom, in the tile's rounded corners.
    Rectangle {
        id: level
        objectName: "level"

        readonly property real fullTop: tile.height - height

        visible: tile.isSlider
        y: tile.height - height
        width: tile.width
        height: Math.round(tile.value * tile.height)
        color: Theme.color.accent
        bottomLeftRadius: Theme.radius.panel
        bottomRightRadius: Theme.radius.panel
        // The top corners round only as the level reaches them.
        topLeftRadius: Math.max(0, Theme.radius.panel - level.fullTop)
        topRightRadius: Math.max(0, Theme.radius.panel - level.fullTop)
    }

    Glyph {
        id: sliderGlyph

        visible: tile.isSlider
        anchors.horizontalCenter: parent.horizontalCenter
        y: tile.height - height - Theme.space.md
        name: tile.glyph
        size: 24
        color: level.height > tile.height - y - Theme.space.xxs ? Theme.color.accentLabel : Theme.color.label
    }

    TapHandler {
        enabled: !tile.isSlider
        onTapped: tile.toggle()
    }

    // A slider's glyph takes taps in a 48-pixel square around it. A drag
    // that starts there still moves the level.
    Item {
        objectName: "glyphArea"

        x: (tile.width - width) / 2
        y: sliderGlyph.y + (sliderGlyph.height - height) / 2
        width: 48
        height: 48

        TapHandler {
            enabled: tile.isSlider
            onTapped: tile.glyphTapped()
        }
    }

    DragHandler {
        id: drag

        property real startValue: 0

        enabled: tile.isSlider
        target: null
        xAxis.enabled: false
        onActiveChanged: {
            if (active)
                startValue = tile.value;
        }
        onActiveTranslationChanged: {
            if (active)
                tile.setValue(startValue - activeTranslation.y / tile.height);
        }
    }
}
