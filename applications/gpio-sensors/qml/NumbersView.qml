// What a sensor says now, large, with the lowest and highest of the last
// minute.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Column {
    id: numbers

    required property I2c i2c
    // How many there will be, until they come.
    property int expected: 1
    readonly property int count: i2c.graphs.reduce((sum, graph) => sum + graph.values.length, 0) || expected
    readonly property int columns: Math.max(1, Math.min(3, count, Math.floor(width / 170)))

    spacing: Theme.space.sm

    Flow {
        width: parent.width
        spacing: numbers.spacing

        Repeater {
            model: numbers.count

            Rectangle {
                id: tile

                required property int index
                readonly property var now: numbers.i2c.values[index] ?? null
                readonly property point extent: numbers.i2c.history.size > 0 ? numbers.i2c.history.extent(index)
                                                                             : Qt.point(NaN, NaN)
                readonly property int decimals: now === null || now.value.indexOf(".") < 0
                                                ? 0 : now.value.length - now.value.indexOf(".") - 1

                width: Math.floor((numbers.width - (numbers.columns - 1) * numbers.spacing) / numbers.columns)
                height: 116
                radius: Theme.radius.card
                color: Theme.color.secondaryGroupedBackground

                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    x: Theme.space.md
                    width: parent.width - 2 * x
                    spacing: Theme.space.xxs

                    Label {
                        width: parent.width
                        textStyle: Theme.type.footnote
                        color: Theme.color.secondaryLabel
                        elide: Text.ElideRight
                        text: tile.now?.name ?? " "
                    }
                    Label {
                        objectName: "value" + tile.index

                        width: parent.width
                        textStyle: Theme.type.title1
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: 14
                        text: tile.now === null ? "–" : tile.now.value + " " + tile.now.unit
                    }
                    Label {
                        objectName: "extent" + tile.index

                        width: parent.width
                        textStyle: Theme.type.caption1
                        color: Theme.color.secondaryLabel
                        elide: Text.ElideRight
                        text: tile.now === null || isNaN(tile.extent.x) ? " "
                              : tile.extent.x.toFixed(tile.decimals) + " to " + tile.extent.y.toFixed(tile.decimals)
                    }
                }
            }
        }
    }
    Label {
        x: Theme.space.md
        textStyle: Theme.type.footnote
        color: Theme.color.secondaryLabel
        text: "Under each number: its lowest and highest in the last minute."
    }
}
