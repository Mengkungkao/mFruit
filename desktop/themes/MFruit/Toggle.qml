// An on/off switch.
//
//     Toggle { checked: wifi.enabled; onToggled: wifi.enabled = checked }
//
// It is a Qt Quick Templates Switch: Space toggles it, screen readers know
// it, and the knob can be dragged. A click sets checked itself, which ends a
// binding on checked: to follow a value that can also change elsewhere, use
// a Binding element, as the Gallery does.
import QtQuick
import QtQuick.Templates as T

T.Switch {
    id: control

    implicitWidth: implicitIndicatorWidth + leftPadding + rightPadding
    implicitHeight: implicitIndicatorHeight + topPadding + bottomPadding
    padding: 0

    indicator: Item {
        implicitWidth: 52
        implicitHeight: 32
        x: control.leftPadding
        y: control.topPadding + (control.availableHeight - height) / 2
        opacity: control.enabled ? 1 : 0.4

        Rectangle {
            anchors.fill: parent
            anchors.margins: -3
            radius: Theme.radius.pill
            color: "transparent"
            border.width: 2
            border.color: Theme.color.focusRing
            visible: control.visualFocus
        }

        Rectangle {
            id: track

            anchors.fill: parent
            radius: Theme.radius.pill
            color: control.checked ? Theme.color.accent : Theme.color.fill
            // On or off has to show without the colour too.
            border.width: Theme.highContrast ? 1 : 0
            border.color: Theme.color.label

            Behavior on color {
                ColorAnimation {
                    duration: Theme.motion.fade
                }
            }
        }

        Item {
            id: knob
            objectName: "knob"

            readonly property real travel: track.width - width - 4

            x: 2 + control.visualPosition * travel
            y: 2
            width: 28
            height: 28

            // While dragged it follows the pointer; otherwise it springs.
            Behavior on x {
                enabled: !control.down
                Spring {
                    preset: Theme.motion.snappy
                }
            }

            Rectangle {
                y: 1
                width: parent.width
                height: parent.height
                radius: Theme.radius.pill
                color: Theme.color.shadow
            }
            // The knob is white in light and in dark, like the paper it stands for.
            Rectangle {
                anchors.fill: parent
                radius: Theme.radius.pill
                color: "#ffffff"
                border.width: 1
                border.color: Theme.color.separator
            }
        }
    }
}
