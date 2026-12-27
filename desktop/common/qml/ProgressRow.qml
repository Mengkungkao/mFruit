// A row with how far something is, on a GroupedList's card: a bar, or a
// turning wheel while that is not known.
//
//     ProgressRow { text: "Downloading"; progress: updates.progress }
import QtQuick
import MFruit

Item {
    id: row

    // For screen readers.
    property string text: ""
    // From 0 to 1; less than 0 when it is not known.
    property real progress: -1
    readonly property bool known: progress >= 0
    // For tests: how much of the bar is filled.
    readonly property real filled: known ? fill.width / track.width : 0
    // Where it is in its column, for the line under it.
    readonly property bool last: Positioner.isLastItem

    implicitWidth: 320
    implicitHeight: Theme.space.touchTarget
    Accessible.role: Accessible.ProgressBar
    Accessible.name: text
    Accessible.description: known ? Math.round(progress * 100) + "%" : ""

    Rectangle {
        id: track

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.space.md
        anchors.verticalCenter: parent.verticalCenter
        height: 6
        radius: height / 2
        visible: row.known
        color: Theme.color.separator

        Rectangle {
            id: fill

            width: Math.max(parent.height, parent.width * Math.min(1, Math.max(0, row.progress)))
            height: parent.height
            radius: height / 2
            color: Theme.color.accent
        }
    }

    ActivityIndicator {
        anchors.centerIn: parent
        visible: !row.known
        running: visible
    }

    Rectangle {
        x: Theme.space.md
        y: row.height - height
        width: row.width - x
        height: 1
        visible: !row.last
        color: Theme.color.separator
    }
}
