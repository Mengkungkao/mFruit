// One value against another, as a pen that draws: the last minute as a line,
// with a dot where it is now.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes
import MFruit

Column {
    id: xy

    required property I2c i2c
    property int across: 0
    property int up: 1

    readonly property History history: i2c.history
    readonly property int count: i2c.graphs.reduce((sum, graph) => sum + graph.values.length, 0)
    readonly property var acrossGraph: i2c.graphs.find(graph => graph.values.includes(across)) ?? null
    readonly property var upGraph: i2c.graphs.find(graph => graph.values.includes(up)) ?? null
    // Of one thing both ways, as Accel X and Accel Y: on one scale, a circle is
    // round.
    readonly property bool alike: acrossGraph !== null && acrossGraph.values.includes(up)
    readonly property point acrossRange: rangeOf(acrossGraph, across, history.size)
    readonly property point upRange: rangeOf(upGraph, up, history.size)
    readonly property var lines: history.size > 0 && count > 1
                                 ? history.trace(across, up, plot.width, plot.height, acrossRange, upRange) : []
    readonly property point now: lines.length > 0 ? lines[lines.length - 1][lines[lines.length - 1].length - 1]
                                                  : Qt.point(0, 0)

    // The number of readings is only named so that this is worked out again.
    function rangeOf(graph: var, value: int, size: int): point {
        return graph === null || size < 0 ? Qt.point(0, 1)
               : history.range(alike ? [across, up] : [value], graph.least);
    }

    function digits(graph: var): int {
        return graph === null ? 0 : Math.max(0, Math.round(Math.log10(20 / graph.least)));
    }

    function span(graph: var, range: point): string {
        return graph === null ? "" : range.x.toFixed(digits(graph)) + " to " + range.y.toFixed(digits(graph))
                                     + " " + graph.unit;
    }

    spacing: Theme.space.sm

    Rectangle {
        width: parent.width
        height: plot.height + 2 * Theme.space.md + labels.height + Theme.space.xs
        radius: Theme.radius.card
        color: Theme.color.secondaryGroupedBackground

        Item {
            id: plot

            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.space.md
            width: Math.min(parent.width - 2 * Theme.space.md, 400)
            height: width

            Repeater {
                model: 5

                Item {
                    id: line

                    required property int index

                    anchors.fill: parent
                    opacity: index === 2 ? 1 : 0.5

                    Rectangle {
                        y: line.index * (plot.height - 1) / 4
                        width: plot.width
                        height: 1
                        color: Theme.color.separator
                    }
                    Rectangle {
                        x: line.index * (plot.width - 1) / 4
                        width: 1
                        height: plot.height
                        color: Theme.color.separator
                    }
                }
            }
            Shape {
                anchors.fill: parent
                preferredRendererType: Shape.CurveRenderer
                visible: xy.lines.some(line => line.length > 1)

                ShapePath {
                    strokeColor: Theme.color.accent
                    strokeWidth: 2
                    capStyle: ShapePath.RoundCap
                    joinStyle: ShapePath.RoundJoin
                    fillColor: "transparent"

                    PathMultiline {
                        paths: xy.lines.filter(line => line.length > 1)
                    }
                }
            }
            Rectangle {
                x: xy.now.x - width / 2
                y: xy.now.y - height / 2
                width: 14
                height: 14
                radius: Theme.radius.pill
                visible: xy.lines.length > 0
                color: Theme.color.accent
                border.width: 2
                border.color: Theme.color.secondaryGroupedBackground
            }
        }
        Label {
            id: labels

            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: plot.bottom
            anchors.topMargin: Theme.space.xs
            width: plot.width
            horizontalAlignment: Text.AlignHCenter
            textStyle: Theme.type.caption1
            color: Theme.color.secondaryLabel
            elide: Text.ElideRight
            text: xy.count > 1 ? "Across: " + xy.span(xy.acrossGraph, xy.acrossRange) + "   ·   Up: "
                                 + xy.span(xy.upGraph, xy.upRange) : " "
        }
    }

    GroupedList {
        width: parent.width
        footer: "Restart clears the drawing."

        ChoiceRow {
            objectName: "xyAcross"

            text: "Across"
            value: xy.i2c.values[xy.across]?.name ?? "–"
            less: xy.across > 0
            more: xy.across < xy.count - 1
            onStepped: by => xy.across += by
        }
        ChoiceRow {
            objectName: "xyUp"

            text: "Up"
            value: xy.i2c.values[xy.up]?.name ?? "–"
            less: xy.up > 0
            more: xy.up < xy.count - 1
            onStepped: by => xy.up += by
        }
    }
}
