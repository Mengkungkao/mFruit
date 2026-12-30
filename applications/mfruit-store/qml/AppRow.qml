// An app in one of mFruit Store's lists: its icon, its name, what it is,
// and a button to get, open or update it.
import QtQuick
import QtQuick.Templates as T
import MFruit

T.AbstractButton {
    id: row

    property string summary: ""
    property url iconSource: ""
    // Under the button, such as "Pi-Apps".
    property string note: ""
    // What the button does, "Get", "Open" or "Update", or "" for no button;
    // and what is being done to the app: see RowButton.
    property string command: ""
    property bool busy: false
    property real progress: -1
    property bool cancellable: false
    // The keyboard is on it.
    property bool current: false

    signal acted()

    implicitWidth: 320
    implicitHeight: 80
    leftPadding: Theme.space.xs
    rightPadding: Theme.space.xs
    // The list has the keyboard.
    focusPolicy: Qt.NoFocus

    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.description: summary

    background: Rectangle {
        radius: Theme.radius.card
        color: row.down ? Theme.color.highlight : "transparent"
        border.width: row.current ? 2 : 0
        border.color: Theme.color.focusRing

        Rectangle {
            x: row.leftPadding + texts.x
            y: parent.height - height
            width: parent.width - x - row.rightPadding
            height: 1
            visible: !row.current
            color: Theme.color.separator
        }
    }

    contentItem: Item {
        AppIcon {
            id: icon

            anchors.verticalCenter: parent.verticalCenter
            size: 56
            source: row.iconSource
            shaped: true
            name: row.text
            // The row takes the taps.
            enabled: false
        }

        Column {
            id: texts

            anchors.left: icon.right
            anchors.leftMargin: Theme.space.sm
            anchors.right: trailing.left
            anchors.rightMargin: Theme.space.xs
            anchors.verticalCenter: parent.verticalCenter

            Label {
                width: parent.width
                textStyle: Theme.type.headline
                elide: Text.ElideRight
                text: row.text
            }
            Label {
                width: parent.width
                visible: text !== ""
                textStyle: Theme.type.footnote
                color: Theme.color.secondaryLabel
                elide: Text.ElideRight
                text: row.summary
            }
        }

        Column {
            id: trailing

            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter

            RowButton {
                objectName: "rowButton"

                visible: row.command !== "" || row.busy
                text: row.command
                busy: row.busy
                progress: row.progress
                cancellable: row.cancellable
                onClicked: row.acted()
            }
            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: text !== ""
                textStyle: Theme.type.caption2
                color: Theme.color.secondaryLabel
                text: row.note
            }
        }
    }
}
