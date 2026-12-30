// The last minute of what a sensor measures, with what it says now. X, Y and Z
// of one thing are three lines in one graph.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes
import MFruit

Rectangle {
    id: card

    required property History history
    // As I2c has them.
    required property var graph
    required property var values

    readonly property string name: graph.name
    readonly property bool several: graph.values.length > 1
    // There is a line to see.
    readonly property bool drawn: lines.some(line => line.length > 0)
    readonly property var colors: several ? [Theme.color.red, Theme.color.green, Theme.color.blue]
                                          : [Theme.color.accent]
    // From its lowest (x) to its highest (y).
    readonly property point range: history.size >= 0 ? history.range(graph.values, graph.least) : Qt.point(0, 1)
    readonly property var lines: graph.values.map(value => history.size < 0 ? []
        : history.lines(value, plot.width, plot.height, range.x, range.y))
    readonly property int decimals: Math.max(0, Math.round(Math.log10(20 / graph.least)))

    height: column.height + 2 * Theme.space.md
    radius: Theme.radius.card
    color: Theme.color.secondaryGroupedBackground

    Column {
        id: column

        x: Theme.space.md
        y: Theme.space.md
        width: parent.width - 2 * x
        spacing: Theme.space.xs

        Item {
            width: parent.width
            height: numbers.height

            Label {
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - numbers.width - Theme.space.sm
                textStyle: Theme.type.footnote
                color: Theme.color.secondaryLabel
                elide: Text.ElideRight
                text: card.several ? card.name + " (" + card.graph.unit + ")" : card.name
            }
            Row {
                id: numbers

                anchors.right: parent.right
                spacing: Theme.space.md

                Repeater {
                    model: card.graph.values

                    Row {
                        id: number

                        required property int modelData
                        required property int index
                        readonly property var value: card.values[modelData] ?? null

                        spacing: Theme.space.xxs

                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 8
                            height: 8
                            radius: Theme.radius.pill
                            visible: card.several
                            color: card.colors[number.index]
                        }
                        Label {
                            objectName: "value" + number.modelData

                            // The numbers do not push each other about.
                            width: card.several ? Math.max(64, implicitWidth) : implicitWidth
                            textStyle: card.several ? Theme.type.footnote : Theme.type.title2
                            text: number.value === null ? "–"
                                  : card.several ? "XYZ"[number.index] + " " + number.value.value
                                  : number.value.value + " " + number.value.unit
                        }
                    }
                }
            }
        }

        Item {
            id: plot

            width: parent.width
            height: 88

            Repeater {
                model: 3

                Rectangle {
                    required property int index

                    y: index * (plot.height - 1) / 2
                    width: plot.width
                    height: 1
                    color: Theme.color.separator
                    opacity: 0.5
                }
            }
            Repeater {
                model: card.graph.values.length

                Shape {
                    id: line

                    required property int index

                    anchors.fill: parent
                    preferredRendererType: Shape.CurveRenderer
                    visible: card.lines[index].length > 0

                    ShapePath {
                        strokeColor: card.colors[line.index]
                        strokeWidth: 2
                        capStyle: ShapePath.RoundCap
                        joinStyle: ShapePath.RoundJoin
                        fillColor: "transparent"

                        PathMultiline {
                            paths: card.lines[line.index]
                        }
                    }
                }
            }
        }

        Item {
            width: parent.width
            height: from.height

            Label {
                id: from

                textStyle: Theme.type.caption1
                color: Theme.color.secondaryLabel
                text: "Last minute"
            }
            Label {
                anchors.right: parent.right
                textStyle: Theme.type.caption1
                color: Theme.color.secondaryLabel
                text: card.range.x.toFixed(card.decimals) + " to " + card.range.y.toFixed(card.decimals)
                      + " " + card.graph.unit
            }
        }
    }
}
