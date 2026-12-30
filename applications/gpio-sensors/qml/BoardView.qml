// The sensor's little board, held as the person holds it: a box with its chip
// on top and its axes X, Y and Z, seen from the front and a little from above.
// Drawn with QtQuick.Shapes; so few faces need no 3D engine.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes
import MFruit

Item {
    id: board

    // From the sensor to the room, where X is to the right, Y away and Z up.
    property quaternion attitude: Qt.quaternion(1, 0, 0, 0)

    readonly property real unit: Math.min(width / 4.2, height / 3.7)
    // How far from its middle its sides are.
    readonly property vector3d size: Qt.vector3d(1, 0.76, 0.09)
    // How far above the viewer is.
    readonly property real above: 28 * Math.PI / 180
    readonly property real away: 6
    // How far to the left the viewer is, so that no axis hides another when the
    // board lies flat.
    readonly property real aside: 20 * Math.PI / 180
    readonly property color base: Theme.color.indigo

    readonly property var angles: {
        const q = attitude;
        const degrees = 180 / Math.PI;
        const pitch = Math.max(-1, Math.min(1, 2 * (q.scalar * q.y - q.z * q.x)));
        return [Math.atan2(2 * (q.scalar * q.x + q.y * q.z), 1 - 2 * (q.x * q.x + q.y * q.y)),
                Math.asin(pitch),
                Math.atan2(2 * (q.scalar * q.z + q.x * q.y), 1 - 2 * (q.y * q.y + q.z * q.z))]
            .map(angle => Math.round(angle * degrees));
    }

    // A point of the board in the room, as the viewer stands in it.
    function turned(p: vector3d): vector3d {
        const at = attitude.times(p);
        return Qt.vector3d(at.x * Math.cos(aside) + at.y * Math.sin(aside),
                           at.y * Math.cos(aside) - at.x * Math.sin(aside), at.z);
    }

    // A point of the room, as it is seen: x and y in units, z towards the viewer.
    function seen(p: vector3d): vector3d {
        const near = p.z * Math.sin(above) - p.y * Math.cos(above);
        const scale = away / (away - near);
        return Qt.vector3d(p.x * scale, (p.z * Math.cos(above) + p.y * Math.sin(above)) * scale, near);
    }

    // Where a point of the board is on the screen.
    function place(p: vector3d): point {
        return screen(turned(p));
    }

    function screen(p: vector3d): point {
        const at = seen(p);
        return Qt.point(width / 2 + at.x * unit, height / 2 - at.y * unit);
    }

    // Whether the side that faces that way can be seen.
    function sees(normal: vector3d): bool {
        const n = turned(normal);
        const middle = turned(normal.times(size));
        const eye = Qt.vector3d(0, -Math.cos(above) * away, Math.sin(above) * away);
        return n.dotProduct(eye.minus(middle)) > 0;
    }

    Accessible.role: Accessible.Graphic
    Accessible.name: "How the sensor is held"
    Accessible.description: "Roll " + angles[0] + "°, pitch " + angles[1] + "°, heading " + angles[2] + "°"

    component Face: Shape {
        id: face

        property list<point> points
        property color fill
        property color line: fill

        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: face.line
            strokeWidth: 1
            joinStyle: ShapePath.RoundJoin
            fillColor: face.fill

            PathPolyline {
                path: face.points
            }
        }
    }

    // The table, so that one sees what is level.
    Face {
        fill: Theme.color.quaternaryFill
        line: Theme.color.separator
        points: Array.from({ length: 49 }, (_, i) => board.screen(
            Qt.vector3d(1.5 * Math.cos(i * Math.PI / 24), 1.5 * Math.sin(i * Math.PI / 24), -0.8)))
    }

    // The six sides. It is a box: those that can be seen do not hide each other.
    Repeater {
        model: [Qt.vector3d(1, 0, 0), Qt.vector3d(-1, 0, 0), Qt.vector3d(0, 1, 0),
                Qt.vector3d(0, -1, 0), Qt.vector3d(0, 0, 1), Qt.vector3d(0, 0, -1)]

        Face {
            required property vector3d modelData
            // Two directions along the side.
            readonly property vector3d along: Qt.vector3d(modelData.y, modelData.z, modelData.x)
            readonly property vector3d across: modelData.crossProduct(along)
            // Light comes from above, the left and the viewer.
            readonly property real light: board.turned(modelData)
                                          .dotProduct(Qt.vector3d(-0.3, -0.5, 0.81))

            z: 1
            visible: board.sees(modelData)
            fill: Qt.darker(board.base, 1.9 - 0.9 * Math.max(0, light))
            points: [[1, 1], [1, -1], [-1, -1], [-1, 1], [1, 1]].map(corner => board.place(
                modelData.plus(along.times(corner[0])).plus(across.times(corner[1])).times(board.size)))
        }
    }

    // The chip on top, with the dot that marks its corner.
    Face {
        z: 1
        visible: board.sees(Qt.vector3d(0, 0, 1))
        fill: "#1c1c1e"
        points: [[1, 1], [1, -1], [-1, -1], [-1, 1], [1, 1]].map(corner => board.place(
            Qt.vector3d(0.26 * corner[0], 0.26 * corner[1], board.size.z)))
    }
    Face {
        z: 1
        visible: board.sees(Qt.vector3d(0, 0, 1))
        fill: "#8e8e93"
        points: Array.from({ length: 13 }, (_, i) => board.place(
            Qt.vector3d(-0.17 + 0.035 * Math.cos(i * Math.PI / 6), 0.17 + 0.035 * Math.sin(i * Math.PI / 6),
                        board.size.z)))
    }

    // The axes come out of the sides: before the box when their side is seen,
    // behind it when it is not.
    Repeater {
        model: [{ name: "X", way: Qt.vector3d(1, 0, 0), from: board.size.x, to: 1.5, color: Theme.color.red },
                { name: "Y", way: Qt.vector3d(0, 1, 0), from: board.size.y, to: 1.3, color: Theme.color.green },
                { name: "Z", way: Qt.vector3d(0, 0, 1), from: board.size.z, to: 0.85, color: Theme.color.blue }]

        Item {
            id: axis

            required property var modelData
            readonly property point from: board.place(modelData.way.times(modelData.from))
            readonly property point to: board.place(modelData.way.times(modelData.to))
            readonly property point end: board.place(modelData.way.times(modelData.to + 0.17))

            anchors.fill: parent
            z: board.sees(modelData.way) ? 2 : 0

            Shape {
                anchors.fill: parent
                preferredRendererType: Shape.CurveRenderer

                ShapePath {
                    strokeColor: axis.modelData.color
                    strokeWidth: 4
                    capStyle: ShapePath.RoundCap
                    fillColor: "transparent"

                    PathPolyline {
                        path: [axis.from, axis.to]
                    }
                }
            }
            Label {
                x: axis.end.x - width / 2
                y: axis.end.y - height / 2
                textStyle: Theme.type.footnote
                emphasized: true
                text: axis.modelData.name
            }
        }
    }
}
