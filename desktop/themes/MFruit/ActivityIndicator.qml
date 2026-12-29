// Something is under way: a ring of eight short bars, fading round from the
// brightest, that turns while running is true.
//
//     ActivityIndicator { running: client.busy }
//
// It turns a bar at a time, eight times a second, and stops when it is hidden
// or not running. Each step draws the whole window: turning smoothly, 60 times
// a second, took a Raspberry Pi 4 half a processor for as long as an app
// installed. A spinner is small movement, so it turns under Reduce Motion too.
pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: root

    property bool running: true
    // The ring's diameter, in pixels.
    property int size: 28
    property color color: Theme.color.secondaryLabel

    implicitWidth: size
    implicitHeight: size

    Accessible.role: Accessible.Animation
    Accessible.name: qsTr("Loading")

    Item {
        id: ring
        objectName: "ring"

        anchors.fill: parent

        Repeater {
            model: 8

            Rectangle {
                id: bar

                required property int index

                x: (ring.width - width) / 2
                width: Math.max(2, Math.round(root.size * 0.1))
                height: Math.round(root.size * 0.3)
                radius: width / 2
                color: root.color
                // The brightest leads as the ring turns clockwise.
                opacity: 1 - bar.index * 0.11
                transform: Rotation {
                    origin.x: bar.width / 2
                    origin.y: ring.height / 2
                    angle: -45 * bar.index
                }
            }
        }
    }

    Timer {
        interval: 125
        repeat: true
        running: root.running && root.visible
        onTriggered: ring.rotation = (ring.rotation + 45) % 360
    }
}
