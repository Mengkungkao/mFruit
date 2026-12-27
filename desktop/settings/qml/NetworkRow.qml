// A Wi-Fi network in a list: its name, a spinner while it is being joined,
// a lock when it needs a password, and its signal as arcs of the wifi
// glyph (the missing ones faint, as in the status bar). The network joined
// has a checkmark before its name. With hasInfo, a button at the end opens
// its details.
//
//     NetworkRow { text: "Home"; bars: 3; secured: true; joined: true; hasInfo: true; onInfoClicked: details.open() }
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

ListRow {
    id: row

    // 1 to 3.
    property int bars: 3
    property bool secured: false
    property bool joined: false
    property bool joining: false
    property bool hasInfo: false
    readonly property alias infoButton: infoButton

    signal infoClicked()

    leftPadding: joined ? Theme.space.md + 20 + Theme.space.sm : Theme.space.md
    rightPadding: marks.anchors.rightMargin + marks.width + Theme.space.xs

    Accessible.description: [joined ? "Joined" : joining ? "Joining" : "", secured ? "Secured" : "Open",
                             "Signal " + bars + " of 3"].filter(part => part !== "").join(", ")

    Glyph {
        objectName: "joinedMark"
        x: Theme.space.md
        anchors.verticalCenter: parent.verticalCenter
        visible: row.joined
        name: "checkmark"
        size: 20
        weight: 2.4
        color: Theme.color.accent
    }

    Row {
        id: marks

        anchors.right: parent.right
        // The button's glyph lines up with the other rows' ends.
        anchors.rightMargin: Theme.space.md - (row.hasInfo ? infoButton.end : 0)
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.space.sm

        ActivityIndicator {
            objectName: "joiningSpinner"
            anchors.verticalCenter: parent.verticalCenter
            visible: row.joining
            running: row.joining
            size: 18
        }
        Glyph {
            objectName: "lock"
            anchors.verticalCenter: parent.verticalCenter
            visible: row.secured
            name: "lock"
            size: 16
        }
        Item {
            anchors.verticalCenter: parent.verticalCenter
            width: 22
            height: 22

            Glyph {
                name: "wifi"
                size: 22
                weight: 2.2
                color: Theme.color.quaternaryLabel
                visible: row.bars < 3
            }
            Glyph {
                objectName: "signal"
                name: row.bars >= 3 ? "wifi" : row.bars === 2 ? "wifi2" : "wifi1"
                size: 22
                weight: 2.2
            }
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
