// An app in one of mFruit Store's lists: its icon, its name and what it is.
import QtQuick
import QtQuick.Templates as T
import MFruit

T.AbstractButton {
    id: row

    property string summary: ""
    property url iconSource: ""
    // Said on the right, such as "Installed".
    property string note: ""
    // The keyboard is on it.
    property bool current: false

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

        Row {
            id: trailing

            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.space.xs

            Label {
                anchors.verticalCenter: parent.verticalCenter
                visible: text !== ""
                textStyle: Theme.type.footnote
                color: Theme.color.secondaryLabel
                text: row.note
            }
            Glyph {
                anchors.verticalCenter: parent.verticalCenter
                name: "chevronRight"
                size: 16
                weight: 2.4
                color: Theme.color.tertiaryLabel
            }
        }
    }
}
