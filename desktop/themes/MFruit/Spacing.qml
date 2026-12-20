// Spacing on a 4-pixel grid. Every gap, margin and padding is one of these.
import QtQuick

QtObject {
    readonly property int unit: 4

    readonly property int xxs: 4
    readonly property int xs: 8
    readonly property int sm: 12
    readonly property int md: 16
    readonly property int lg: 20
    readonly property int xl: 24
    readonly property int xxl: 32
    readonly property int xxxl: 48

    // The space between a screen's edge and its content.
    readonly property int margin: md
    // The smallest size of anything a finger or the pointer has to hit.
    readonly property int touchTarget: 44

    // Every step, smallest first, for galleries and tests.
    readonly property var steps: [
        { name: "xxs", value: xxs },
        { name: "xs", value: xs },
        { name: "sm", value: sm },
        { name: "md", value: md },
        { name: "lg", value: lg },
        { name: "xl", value: xl },
        { name: "xxl", value: xxl },
        { name: "xxxl", value: xxxl }
    ]
}
