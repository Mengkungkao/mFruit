// What KeyboardHide shows: a keyboard and an arrow down, on a tab with its
// top corners round. As tall as a finger needs.
import QtQuick
import MFruit

Item {
    id: button

    signal clicked

    implicitWidth: 72
    implicitHeight: Theme.space.touchTarget
    width: implicitWidth
    height: implicitHeight

    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Hide Keyboard")
    Accessible.onPressAction: button.clicked()

    Rectangle {
        anchors.fill: parent
        topLeftRadius: Theme.radius.card
        topRightRadius: Theme.radius.card
        color: Theme.material.thick.fallback
        border.width: 1
        border.color: Theme.material.thick.border
    }
    Rectangle {
        anchors.fill: parent
        topLeftRadius: Theme.radius.card
        topRightRadius: Theme.radius.card
        color: area.pressed ? Theme.color.fill : area.containsMouse ? Theme.color.tertiaryFill : "transparent"
    }
    Row {
        anchors.centerIn: parent
        spacing: Theme.space.xxs

        Glyph {
            anchors.verticalCenter: parent.verticalCenter
            name: "keyboard"
            size: 24
            color: Theme.color.label
        }
        Glyph {
            anchors.verticalCenter: parent.verticalCenter
            name: "chevronDown"
            size: 14
            weight: 2.5
            color: Theme.color.secondaryLabel
        }
    }
    MouseArea {
        id: area

        anchors.fill: parent
        hoverEnabled: true
        onClicked: button.clicked()
    }
}
