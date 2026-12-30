// One of the figures at the top: its name, its value now and the last two
// minutes. With the pointer on it, the value where the pointer is.
import QtQuick
import MFruit

Rectangle {
    id: tile

    required property Meter meter
    property string title: ""
    // Without the line, on a low window.
    property bool low: false
    // Seconds from one value to the next.
    property int every: 2
    readonly property int marked: hover.hovered && !low ? graph.placeAt(hover.point.position.x - graph.x) : -1

    implicitWidth: 200
    // At least; larger text takes more.
    implicitHeight: Math.max(low ? 64 : 116, value.y + value.height + (low ? Theme.space.xs : 52))
    radius: Theme.radius.card
    color: Theme.color.secondaryGroupedBackground

    Accessible.role: Accessible.StaticText
    Accessible.name: title + ", " + meter.text + ", " + meter.note

    HoverHandler {
        id: hover
    }

    Label {
        id: name

        x: Theme.space.sm
        y: Theme.space.xs
        textStyle: Theme.type.footnote
        color: Theme.color.secondaryLabel
        text: tile.title
    }
    Label {
        id: value

        objectName: "value"
        anchors.left: name.left
        anchors.top: name.bottom
        textStyle: Theme.type.title3
        emphasized: true
        color: tile.meter.alarming ? Theme.color.danger : Theme.color.label
        text: tile.meter.text
    }
    Label {
        objectName: "note"
        anchors.left: value.right
        anchors.leftMargin: Theme.space.xs
        anchors.right: parent.right
        anchors.rightMargin: Theme.space.sm
        anchors.baseline: value.baseline
        horizontalAlignment: Text.AlignRight
        elide: Text.ElideRight
        textStyle: Theme.type.footnote
        color: Theme.color.secondaryLabel
        text: tile.marked < 0 ? tile.meter.note
                              : tile.marked === 0 ? tile.meter.wordsAt(0) + " now"
                                                  : tile.meter.wordsAt(tile.marked) + ", " + tile.marked * tile.every + " s ago"
    }

    Graph {
        id: graph

        objectName: "graph"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: value.bottom
        anchors.bottom: parent.bottom
        anchors.leftMargin: Theme.space.sm
        anchors.rightMargin: Theme.space.sm
        anchors.topMargin: Theme.space.xs
        anchors.bottomMargin: Theme.space.sm
        visible: !tile.low
        meter: tile.meter
        color: tile.meter.alarming ? Theme.color.danger : Theme.color.accent
        marked: tile.marked
    }
}
