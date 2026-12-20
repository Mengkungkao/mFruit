// Light or dark, for the whole Gallery. The SegmentedControl component
// replaces it once it exists.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Rectangle {
    id: picker

    height: 32
    radius: Theme.radius.control
    color: Theme.color.tertiaryFill

    Rectangle {
        x: Theme.dark ? parent.width / 2 + 2 : 2
        y: 2
        width: parent.width / 2 - 4
        height: parent.height - 4
        radius: Theme.radius.control - 2
        color: Theme.dark ? Theme.color.tertiaryBackground : Theme.color.background
        border.width: 1
        border.color: Theme.color.separator

        Behavior on x {
            Spring {
                preset: Theme.motion.snappy
            }
        }
    }

    Row {
        anchors.fill: parent

        Repeater {
            model: ["Light", "Dark"]

            Item {
                id: segment

                required property int index
                required property string modelData

                width: picker.width / 2
                height: picker.height

                Label {
                    anchors.centerIn: parent
                    textStyle: Theme.type.subheadline
                    emphasized: (segment.index === 1) === Theme.dark
                    text: segment.modelData
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: Theme.colorScheme = segment.index === 1 ? Qt.ColorScheme.Dark : Qt.ColorScheme.Light
                }
            }
        }
    }
}
