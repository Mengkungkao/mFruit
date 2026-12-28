// The button of an app in a list: a small pill that says Get, Open or Update;
// or, while something is done to the app, how far that is, with a square to
// stop it when it can be stopped. Its place to tap is larger than it looks.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes
import QtQuick.Templates as T
import MFruit

T.AbstractButton {
    id: button

    property bool busy: false
    // From 0 to 1, or -1 when that is not known.
    property real progress: -1
    property bool cancellable: false

    implicitWidth: 80
    implicitHeight: Theme.space.touchTarget
    // The list has the keyboard.
    focusPolicy: Qt.NoFocus
    enabled: !busy || cancellable

    Accessible.role: Accessible.Button
    Accessible.name: busy ? "Cancel" : text

    background: Item {
        Rectangle {
            anchors.centerIn: parent
            width: parent.width
            height: 30
            radius: Theme.radius.pill
            visible: !button.busy
            color: Theme.color.tertiaryFill

            Rectangle {
                anchors.fill: parent
                radius: parent.radius
                visible: button.down
                color: Theme.color.highlight
            }
        }
    }

    contentItem: Item {
        Label {
            anchors.centerIn: parent
            visible: !button.busy
            textStyle: Theme.type.subheadline
            emphasized: true
            color: Theme.color.accent
            text: button.text
        }
        ActivityIndicator {
            anchors.centerIn: parent
            visible: button.busy && button.progress < 0
        }
        // Made only while there is something to show: lists have many rows.
        Loader {
            anchors.centerIn: parent
            active: button.busy && button.progress >= 0
            sourceComponent: ring
        }
        Rectangle {
            anchors.centerIn: parent
            width: 8
            height: 8
            radius: 2
            visible: button.busy && button.progress >= 0 && button.cancellable
            color: Theme.color.accent
        }
    }

    Component {
        id: ring

        Shape {
            width: 28
            height: 28
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                strokeColor: Theme.color.tertiaryFill
                strokeWidth: 3
                fillColor: "transparent"

                PathAngleArc {
                    centerX: 14
                    centerY: 14
                    radiusX: 12
                    radiusY: 12
                    startAngle: 0
                    sweepAngle: 360
                }
            }
            ShapePath {
                strokeColor: Theme.color.accent
                strokeWidth: 3
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap

                PathAngleArc {
                    centerX: 14
                    centerY: 14
                    radiusX: 12
                    radiusY: 12
                    startAngle: -90
                    sweepAngle: 360 * button.progress
                }
            }
        }
    }
}
