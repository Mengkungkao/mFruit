// Corner radii. Use the named ones (control, card, ...) where they fit, so
// the same kind of surface has the same corners everywhere.
import QtQuick

QtObject {
    readonly property int xs: 4
    readonly property int sm: 8
    readonly property int md: 12
    readonly property int lg: 16
    readonly property int xl: 24
    readonly property int xxl: 32
    // Fully round ends. Qt clamps a radius to half the shorter side.
    readonly property int pill: 9999

    // Buttons, text fields, segmented controls.
    readonly property int control: sm
    // List groups, cards, notification banners.
    readonly property int card: md
    // Popovers, the dock and Control Centre tiles.
    readonly property int panel: lg
    // Sheets and alerts.
    readonly property int sheet: xl

    // App icons are squircles: continuous corners whose radius is this
    // fraction of the icon's size.
    readonly property real iconRatio: 0.2237

    // Every step, smallest first, for galleries and tests.
    readonly property var steps: [
        { name: "xs", value: xs },
        { name: "sm", value: sm },
        { name: "md", value: md },
        { name: "lg", value: lg },
        { name: "xl", value: xl },
        { name: "xxl", value: xxl },
        { name: "pill", value: pill }
    ]
}
