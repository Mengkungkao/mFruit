// A label and an on/off switch, for the Gallery's own settings. The Toggle
// component replaces it once it exists.
import QtQuick
import MFruit

Item {
    id: row

    property alias text: label.text
    property bool checked: false

    signal toggled

    height: Theme.space.touchTarget

    Label {
        id: label

        anchors.verticalCenter: parent.verticalCenter
        textStyle: Theme.type.body
    }

    Rectangle {
        id: track

        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: 44
        height: 26
        radius: Theme.radius.pill
        color: row.checked ? Theme.color.accent : Theme.color.fill

        Behavior on color {
            ColorAnimation {
                duration: Theme.motion.fade
            }
        }

        Rectangle {
            width: 22
            height: 22
            radius: Theme.radius.pill
            y: 2
            x: row.checked ? parent.width - width - 2 : 2
            color: "#ffffff"
            border.width: 1
            border.color: Theme.color.separator

            Behavior on x {
                Spring {
                    preset: Theme.motion.snappy
                }
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        onClicked: row.toggled()
    }
}
