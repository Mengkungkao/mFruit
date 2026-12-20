// Motion: four spring presets for things that move, and durations for the
// rest. Reduce Motion (Theme.reduceMotion) makes the springs land on their
// target in one frame and the movement durations 0; fades keep their time, so
// a change still shows without anything sliding or bouncing.
import QtQuick

QtObject {
    id: motion

    required property bool reduced

    // No overshoot. The default for anything that moves.
    readonly property SpringPreset smooth: SpringPreset {
        name: "smooth"
        response: 0.45
        dampingRatio: 1
        reduced: motion.reduced
    }
    // Quick, with a trace of overshoot: switches, sliders, buttons.
    readonly property SpringPreset snappy: SpringPreset {
        name: "snappy"
        response: 0.3
        dampingRatio: 0.85
        reduced: motion.reduced
    }
    // A visible bounce: icons landing, a banner arriving.
    readonly property SpringPreset bouncy: SpringPreset {
        name: "bouncy"
        response: 0.45
        dampingRatio: 0.65
        reduced: motion.reduced
    }
    // Slow and even: sheets, Control Centre, large surfaces.
    readonly property SpringPreset gentle: SpringPreset {
        name: "gentle"
        response: 0.6
        dampingRatio: 1
        reduced: motion.reduced
    }

    // Durations in milliseconds for NumberAnimation and friends.
    readonly property int fast: reduced ? 0 : 150
    readonly property int medium: reduced ? 0 : 250
    readonly property int slow: reduced ? 0 : 400
    // Opacity changes. Kept with Reduce Motion.
    readonly property int fade: 200

    readonly property int easeOut: Easing.OutCubic
    readonly property int easeInOut: Easing.InOutCubic

    // Every spring preset, for galleries and tests.
    readonly property list<SpringPreset> springs: [smooth, snappy, bouncy, gentle]
}
