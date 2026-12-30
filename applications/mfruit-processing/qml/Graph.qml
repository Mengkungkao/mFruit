// A figure's last two minutes as a line, the newest at the right edge, with a
// dot where the pointer is.
import QtQuick
import QtQuick.Shapes
import MFruit

Item {
    id: graph

    required property Meter meter
    property color color: Theme.color.accent
    // How many places before the newest the dot is, or -1 for none.
    property int marked: -1

    readonly property real step: width / (meter.length - 1)
    readonly property var points: {
        const values = meter.history;
        const range = Math.max(1e-6, meter.top - meter.bottom);
        const all = [];
        for (let i = 0; i < values.length; ++i) {
            const part = Math.max(0, Math.min(1, (values[i] - meter.bottom) / range));
            // Half of the line's width stays inside at the top and the bottom.
            all.push(Qt.point(width - (values.length - 1 - i) * step, height - 1 - part * (height - 2)));
        }
        return all;
    }

    // The place at x, or -1 where there is nothing yet.
    function placeAt(x: real): int {
        const back = Math.round((width - x) / step);
        return back >= 0 && back < points.length ? back : -1;
    }

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        visible: graph.points.length > 1

        // Under the line.
        ShapePath {
            strokeColor: "transparent"
            fillColor: Qt.alpha(graph.color, 0.14)

            PathPolyline {
                path: graph.points.length > 1
                      ? [Qt.point(graph.points[0].x, graph.height), ...graph.points, Qt.point(graph.width, graph.height)]
                      : []
            }
        }
        ShapePath {
            strokeColor: graph.color
            strokeWidth: 2
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            fillColor: "transparent"

            PathPolyline {
                path: graph.points
            }
        }
    }

    Rectangle {
        objectName: "dot"

        readonly property point place: graph.marked >= 0 && graph.marked < graph.points.length
                                       ? graph.points[graph.points.length - 1 - graph.marked] : Qt.point(0, 0)

        x: place.x - width / 2
        y: place.y - height / 2
        width: 12
        height: 12
        radius: Theme.radius.pill
        visible: graph.marked >= 0 && graph.marked < graph.points.length
        color: graph.color
        border.width: 2
        border.color: Theme.color.secondaryGroupedBackground
    }
}
