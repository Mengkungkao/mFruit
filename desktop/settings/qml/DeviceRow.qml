// A Bluetooth device in a list: its name, what it is doing or how it is
// connected, a spinner while something is being done with it, and, with
// hasInfo, a button that opens its details.
//
//     DeviceRow { text: "Keyboard"; value: "Connected"; hasInfo: true; onInfoClicked: details.open() }
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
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
        anchors.rightMargin: row.hasInfo ? Theme.space.md - (infoButton.width - infoGlyph.size) / 2 : Theme.space.md
        anchors.verticalCenter: parent.verticalCenter

        ActivityIndicator {
            objectName: "busySpinner"
            anchors.verticalCenter: parent.verticalCenter
            visible: row.busy
            running: row.busy
            size: 18
        }
        T.AbstractButton {
            id: infoButton
            objectName: "infoButton"

            visible: row.hasInfo
            width: Theme.space.touchTarget
            height: row.height
            focusPolicy: Qt.TabFocus
            Accessible.role: Accessible.Button
            Accessible.name: "Details of " + row.text
            onClicked: row.infoClicked()
            Keys.onReturnPressed: row.infoClicked()
            Keys.onEnterPressed: row.infoClicked()

            Glyph {
                id: infoGlyph

                anchors.centerIn: parent
                name: "info"
                size: 22
                color: Theme.color.accent
                opacity: infoButton.down ? 0.4 : 1
            }
            Rectangle {
                anchors.centerIn: parent
                width: infoGlyph.size + 2 * Theme.space.xs
                height: width
                radius: width / 2
                color: "transparent"
                border.width: 2
                border.color: Theme.color.focusRing
                visible: infoButton.visualFocus
            }
        }
    }
}
