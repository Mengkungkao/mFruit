// Something is under way: a ring of eight short bars, fading round from the
// brightest, that turns while running is true.
//
//     ActivityIndicator { running: client.busy }
//
// It turns on the render thread (a RotationAnimator), so it keeps turning
// smoothly while the rest of the window is busy, and it stops when it is
// hidden or not running. A spinner is small movement, so it turns under
// Reduce Motion too.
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

        RotationAnimator on rotation {
            from: 0
            to: 360
            duration: 1000
            loops: Animation.Infinite
            running: root.running && root.visible
        }
    }
}
