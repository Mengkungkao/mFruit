// A Control Centre tile for a choice of devices: what it is for and the one
// in use, with a chevron that turns once the list is open. A tap, Space or
// Enter asks to open or close the list; the tile does not hold it.
//
//     SoundTile { title: "Output"; name: "JBL Flip 5"; open: listed; onClicked: listed = !listed; Glyph { name: "speaker" } }
import QtQuick
import MFruit

Item {
    id: tile

    property string title: ""
    // The device in use, or a word for none.
    property string name: ""
    property bool open: false
    property Item backdrop: null
    property point backdropOffset: Qt.point(0, 0)
    // Its icon.
    default property alias icon: circle.data

    signal clicked

    implicitWidth: 156
    implicitHeight: 72
    activeFocusOnTab: true

    Accessible.role: Accessible.ButtonDropDown
    Accessible.name: title
    Accessible.description: name
    Accessible.onPressAction: clicked()
    Keys.onSpacePressed: clicked()
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()

    MaterialRect {
        anchors.fill: parent
        radius: Theme.radius.panel
        material: Theme.material.regular
        backdrop: tile.backdrop
        backdropOffset: Qt.point(tile.backdropOffset.x, tile.backdropOffset.y)
    }
    Rectangle {
        anchors.fill: parent
        radius: Theme.radius.panel
        color: Theme.color.highlight
        visible: area.pressed
    }
    Rectangle {
        anchors.fill: parent
        anchors.margins: -3
        radius: Theme.radius.panel + 3
        color: "transparent"
        border.width: 2
        border.color: Theme.color.focusRing
        visible: tile.activeFocus
    }

    Rectangle {
        id: circle

        anchors.verticalCenter: parent.verticalCenter
        x: Theme.space.sm
        width: 32
        height: 32
        radius: Theme.radius.pill
        color: Theme.color.fill
    }

    Column {
        anchors.verticalCenter: parent.verticalCenter
        x: circle.x + circle.width + Theme.space.xs
        width: tile.width - x - Theme.space.xs

        Item {
            width: parent.width
            height: titleLabel.implicitHeight

            Label {
                id: titleLabel

                width: parent.width - chevron.width
                textStyle: Theme.type.subheadline
                emphasized: true
                elide: Text.ElideRight
                text: tile.title
            }
            Glyph {
                id: chevron

                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                name: "chevronRight"
                size: 12
                weight: 2.4
                color: Theme.color.secondaryLabel
                rotation: tile.open ? 90 : 0

                Behavior on rotation {
                    NumberAnimation {
                        duration: Theme.motion.fast
                        easing.type: Theme.motion.easeOut
                    }
                }
            }
        }
        Label {
            width: parent.width
            textStyle: Theme.type.footnote
            color: Theme.color.secondaryLabel
            elide: Text.ElideRight
            text: tile.name
        }
    }

    MouseArea {
        id: area

        anchors.fill: parent
        onClicked: tile.clicked()
    }
}
