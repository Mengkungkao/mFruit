// The main facts about an app beside each other, under its name: Version, Size
// and the like. In a narrow window two go beside each other.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Item {
    id: strip

    // {label, value}; those without a value are not here.
    property var facts: []
    readonly property int columns: width / Math.max(1, facts.length) >= 130 ? Math.max(1, facts.length) : 2
    readonly property real cellWidth: Math.min(200, width / columns)

    implicitHeight: Math.ceil(facts.length / columns) * 56

    Repeater {
        model: strip.facts

        Item {
            id: fact

            required property var modelData
            required property int index
            readonly property int column: index % strip.columns

            x: column * strip.cellWidth
            y: Math.floor(index / strip.columns) * 56
            width: strip.cellWidth
            height: 56

            Accessible.role: Accessible.StaticText
            Accessible.name: modelData.label + ": " + modelData.value

            Rectangle {
                x: 0
                y: Theme.space.xs
                width: 1
                height: parent.height - 2 * y
                visible: fact.column > 0
                color: Theme.color.separator
            }
            Column {
                x: fact.column > 0 ? Theme.space.md : 0
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - x - Theme.space.xs

                Label {
                    width: parent.width
                    textStyle: Theme.type.footnote
                    color: Theme.color.secondaryLabel
                    elide: Text.ElideRight
                    text: fact.modelData.label
                    Accessible.ignored: true
                }
                Label {
                    width: parent.width
                    textStyle: Theme.type.headline
                    elide: Text.ElideRight
                    text: fact.modelData.value
                    Accessible.ignored: true
                }
            }
        }
    }
}
