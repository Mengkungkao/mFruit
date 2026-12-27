// A Bluetooth device in a list: its name, what it is doing or how it is
// connected, a spinner while something is being done with it, and, with
// hasInfo, a button that opens its details.
//
//     DeviceRow { text: "Keyboard"; value: "Connected"; hasInfo: true; onInfoClicked: details.open() }
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

ListRow {
    id: row

    property bool busy: false
    property bool hasInfo: false
    readonly property alias infoButton: infoButton

    signal infoClicked()

    rightPadding: marks.anchors.rightMargin + marks.width + (busy && !hasInfo ? Theme.space.xs : 0)

    Accessible.description: value

    Row {
        id: marks

        anchors.right: parent.right
        // The button is as wide as a finger; its glyph lines up with the
        // other rows' ends.
        anchors.rightMargin: Theme.space.md - (row.hasInfo ? infoButton.end : 0)
        anchors.verticalCenter: parent.verticalCenter

        ActivityIndicator {
            objectName: "busySpinner"
            anchors.verticalCenter: parent.verticalCenter
            visible: row.busy
            running: row.busy
            size: 18
        }
        InfoButton {
            id: infoButton
            objectName: "infoButton"

            visible: row.hasInfo
            height: row.height
            of: row.text
            onChosen: row.infoClicked()
        }
    }
}
