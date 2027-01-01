// The window of Hello Hardware.
import QtQuick
import MFruit

Window {
    id: window

    // From main.py.
    required property var hardware
    readonly property list<string> modes: ["off", "on", "blink"]

    title: "Hello Hardware"
    width: 440
    height: 440
    minimumWidth: 320
    minimumHeight: 400
    visible: true
    color: Theme.color.groupedBackground

    Column {
        anchors.centerIn: parent
        width: Math.min(parent.width - 2 * Theme.space.margin, 400)
        spacing: Theme.space.xl

        Label {
            width: parent.width
            visible: text !== ""
            wrapMode: Text.Wrap
            color: Theme.color.danger
            text: window.hardware.problem
        }

        Column {
            width: parent.width
            spacing: Theme.space.sm

            Label {
                textStyle: Theme.type.headline
                text: "LED on GPIO16"
            }

            SegmentedControl {
                width: parent.width
                enabled: window.hardware.works("led")
                model: ["Off", "On", "Blink"]
                onActivated: index => window.hardware.set_mode(window.modes[index])
            }

            Slider {
                width: parent.width
                enabled: window.hardware.mode === "on"
                startGlyph: "sun"
                from: 0.05
                value: 1
                onMoved: window.hardware.set_brightness(value)
            }
        }

        GroupedList {
            width: parent.width

            ListRow {
                objectName: "button"
                text: "Button on GPIO26"
                value: !window.hardware.works("button") ? "Not there"
                                                        : window.hardware.pressed ? "Pressed" : "Not pressed"
            }
        }
    }
}
