// A row of mutually exclusive choices, the chosen one on a sliding thumb:
//
//     SegmentedControl {
//         model: ["Day", "Week", "Month"]
//         onActivated: index => calendar.range = index
//     }
//
// Tapping a segment, or the left and right arrow keys, selects it: that
// sets currentIndex and emits activated. Setting currentIndex from code
// moves the thumb without activated. A selection ends a binding on
// currentIndex; to follow a value that can also change elsewhere, use a
// Binding element.
pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: control

    property var model: []
    property int currentIndex: 0
    readonly property int count: model ? model.length : 0
    readonly property real segmentWidth: count > 0 ? width / count : width

    signal activated(int index)

    // Selects a segment as a tap does.
    function select(index) {
        if (index < 0 || index >= count || index === currentIndex)
            return;
        currentIndex = index;
        activated(index);
    }

    implicitWidth: Math.max(1, count) * 96
    implicitHeight: 32
    opacity: enabled ? 1 : 0.4
    activeFocusOnTab: true
    Keys.onLeftPressed: select(currentIndex - 1)
    Keys.onRightPressed: select(currentIndex + 1)
    Accessible.role: Accessible.PageTabList

    Rectangle {
        anchors.fill: parent
        anchors.margins: -3
        radius: Theme.radius.control + 3
        color: "transparent"
        border.width: 2
        border.color: Theme.color.focusRing
        visible: control.activeFocus
    }

    Rectangle {
        anchors.fill: parent
        radius: Theme.radius.control
        color: Theme.color.tertiaryFill
        border.width: Theme.highContrast ? 1 : 0
        border.color: Theme.color.separator
    }

    // Lines between segments, except either side of the thumb.
    Repeater {
        model: Math.max(0, control.count - 1)

        Rectangle {
            required property int index

            x: Math.round((index + 1) * control.segmentWidth)
            y: Theme.space.xs
            width: 1
            height: control.height - 2 * Theme.space.xs
            color: Theme.color.separator
            visible: index !== control.currentIndex && index + 1 !== control.currentIndex
        }
    }

    Rectangle {
        id: thumb
        objectName: "thumb"

        x: control.currentIndex * control.segmentWidth + 2
        y: 2
        width: control.segmentWidth - 4
        height: control.height - 4
        visible: control.currentIndex >= 0 && control.currentIndex < control.count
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
        Repeater {
            model: control.model

            Item {
                id: segment

                required property int index
                required property string modelData

                width: control.segmentWidth
                height: control.height

                Accessible.role: Accessible.PageTab
                Accessible.name: modelData
                Accessible.selected: index === control.currentIndex
                Accessible.onPressAction: control.select(index)

                Label {
                    anchors.centerIn: parent
                    width: Math.min(implicitWidth, segment.width - 2 * Theme.space.xs)
                    textStyle: Theme.type.subheadline
                    emphasized: segment.index === control.currentIndex
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    text: segment.modelData
                }
                TapHandler {
                    onTapped: control.select(segment.index)
                }
            }
        }
    }
}
