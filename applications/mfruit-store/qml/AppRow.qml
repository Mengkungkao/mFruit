// An app in mFruit Store's list: its icon, its name and what it is, on a card
// that the first and the last row of a section round off.
import QtQuick
import QtQuick.Templates as T
import MFruit

T.AbstractButton {
    id: row

    property string summary: ""
    property url iconSource: ""
    // Said on the right, such as "Installed".
    property string note: ""
    property bool first: false
    property bool last: false
    // The keyboard is on it.
    property bool current: false

    implicitWidth: 320
    implicitHeight: 64
    leftPadding: Theme.space.md
    rightPadding: Theme.space.md
    // The list has the keyboard.
    focusPolicy: Qt.NoFocus

    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.description: summary

    background: Rectangle {
        color: Theme.color.secondaryGroupedBackground
        topLeftRadius: row.first ? Theme.radius.card : 0
        topRightRadius: row.first ? Theme.radius.card : 0
        bottomLeftRadius: row.last ? Theme.radius.card : 0
        bottomRightRadius: row.last ? Theme.radius.card : 0

        Rectangle {
            anchors.fill: parent
            visible: row.down
            color: Theme.color.highlight
            topLeftRadius: parent.topLeftRadius
            topRightRadius: parent.topRightRadius
            bottomLeftRadius: parent.bottomLeftRadius
            bottomRightRadius: parent.bottomRightRadius
        }
        Rectangle {
            anchors.fill: parent
            visible: row.current
            color: "transparent"
            radius: Theme.radius.card
            border.width: 2
            border.color: Theme.color.focusRing
        }
        Rectangle {
            x: row.leftPadding + texts.x
            y: parent.height - height
            width: parent.width - x
            height: 1
            visible: !row.last
            color: Theme.color.separator
        }
    }

    contentItem: Item {
        AppIcon {
            id: icon

            anchors.verticalCenter: parent.verticalCenter
            size: 44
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
                textStyle: Theme.type.body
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
