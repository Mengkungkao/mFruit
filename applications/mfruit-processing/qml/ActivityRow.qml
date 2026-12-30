// One line of the list: an app or a service, who runs it and what it takes.
import QtQuick
import QtQuick.Templates as T
import MFruit

T.AbstractButton {
    id: row

    property url iconSource: ""
    property string glyph: ""
    property string who: ""
    property string cpuText: ""
    property string memoryText: ""
    // It works at the moment.
    property bool busy: false
    // The columns, as the headings have them; without room for Who it is
    // under the name.
    property real whoWidth: 0
    property real cpuWidth: 0
    property real memoryWidth: 0
    // No rule under it.
    property bool last: false
    // The keyboard is on it.
    property bool current: false

    implicitWidth: 320
    implicitHeight: Math.max(48, texts.implicitHeight + Theme.space.xs)
    leftPadding: Theme.space.md
    rightPadding: Theme.space.md
    hoverEnabled: true
    // The list has the keyboard.
    focusPolicy: Qt.NoFocus

    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.description: who + ", " + cpuText + ", " + memoryText

    background: Item {
        Rectangle {
            anchors.fill: parent
            anchors.leftMargin: Theme.space.xs
            anchors.rightMargin: Theme.space.xs
            anchors.topMargin: 1
            anchors.bottomMargin: 1
            radius: Theme.radius.control
            color: row.down ? Theme.color.fill : row.hovered ? Theme.color.quaternaryFill : "transparent"
            border.width: row.current ? 2 : 0
            border.color: Theme.color.focusRing
        }
        Rectangle {
            x: row.leftPadding + texts.x
            y: parent.height - height
            width: parent.width - x - row.rightPadding
            height: 1
            visible: !row.last && !row.current && !row.hovered
            color: Theme.color.separator
        }
    }

    contentItem: Item {
        AppIcon {
            id: icon

            anchors.verticalCenter: parent.verticalCenter
            size: 32
            source: row.iconSource
            shaped: true
            glyph: row.glyph
            name: row.glyph === "" ? row.text : ""
            color: Theme.color.gray
            // The row takes the taps.
            enabled: false
        }
        Column {
            id: texts

            anchors.left: icon.right
            anchors.leftMargin: Theme.space.sm
            anchors.right: whoLabel.visible ? whoLabel.left : cpuLabel.left
            anchors.rightMargin: Theme.space.xs
            anchors.verticalCenter: parent.verticalCenter

            Label {
                width: parent.width
                textStyle: Theme.type.body
                elide: Text.ElideRight
                text: row.text
            }
            Label {
                objectName: "whoBelow"
                width: parent.width
                visible: row.whoWidth === 0 && row.who !== ""
                textStyle: Theme.type.caption1
                color: Theme.color.secondaryLabel
                elide: Text.ElideRight
                text: row.who
            }
        }
        Label {
            id: whoLabel

            anchors.right: cpuLabel.left
            anchors.verticalCenter: parent.verticalCenter
            width: row.whoWidth
            visible: row.whoWidth > 0
            textStyle: Theme.type.callout
            color: Theme.color.secondaryLabel
            elide: Text.ElideRight
            text: row.who
        }
        Label {
            id: cpuLabel

            anchors.right: memoryLabel.left
            anchors.verticalCenter: parent.verticalCenter
            width: row.cpuWidth
            rightPadding: 16
            horizontalAlignment: Text.AlignRight
            textStyle: Theme.type.callout
            font.features: ({ "tnum": 1 })
            color: row.busy ? Theme.color.label : Theme.color.tertiaryLabel
            text: row.cpuText
        }
        Label {
            id: memoryLabel

            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: row.memoryWidth
            rightPadding: 16
            horizontalAlignment: Text.AlignRight
            textStyle: Theme.type.callout
            font.features: ({ "tnum": 1 })
            text: row.memoryText
        }
    }
}
