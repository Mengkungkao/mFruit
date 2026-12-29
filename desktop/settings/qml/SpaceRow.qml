// The space on the computer, on a GroupedList's card: how much is in use, a
// bar as full as the disk, with a colour for each thing that uses it, and how
// much is available.
//
//     SpaceRow { storage: storage; shades: ({ apps: Theme.color.blue }) }
//
// All that is in use is there at once, grey. What is counted then takes its
// place in it, from the left, so the bar never jumps; what stays grey is the
// system, or not counted yet.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Item {
    id: row

    required property Storage storage
    // The colour of each part, by its id. Those without one stay grey.
    property var shades: ({})
    readonly property var parts: storage.parts.filter(part => shades[part.id] !== undefined)

    implicitWidth: 320
    implicitHeight: content.height + 2 * Theme.space.md
    Accessible.role: Accessible.StaticText
    Accessible.name: storage.usedText + ", " + storage.availableText

    Column {
        id: content

        x: Theme.space.md
        y: Theme.space.md
        width: row.width - 2 * x
        spacing: Theme.space.xs

        Label {
            objectName: "usedText"

            width: parent.width
            textStyle: Theme.type.headline
            elide: Text.ElideRight
            text: row.storage.usedText
        }

        Rectangle {
            id: bar
            objectName: "bar"

            width: parent.width
            height: 20
            radius: Theme.radius.xs
            color: Theme.color.tertiaryFill

            Rectangle {
                objectName: "barUsed"

                width: Math.round(parent.width * row.storage.fullness)
                height: parent.height
                radius: parent.radius
                color: Theme.color.gray
            }

            Row {
                height: parent.height

                Repeater {
                    // As many as there are, so that a new count moves the
                    // ones there and does not make others.
                    model: row.parts.length

                    Item {
                        id: part

                        required property int index
                        readonly property var info: row.parts[index] ?? ({ id: "", bytes: 0, share: 0 })
                        readonly property color shade: row.shades[info.id] ?? "transparent"

                        objectName: "bar-" + info.id
                        // Something always shows.
                        width: info.bytes > 0 ? Math.max(3, Math.round(bar.width * info.share)) : 0
                        height: bar.height
                        visible: width > 0

                        // The first has the bar's corners.
                        Rectangle {
                            width: Math.min(parent.width - 1, 2 * bar.radius)
                            height: parent.height
                            radius: part.x < 1 ? bar.radius : 0
                            color: part.shade
                        }
                        Rectangle {
                            x: Math.min(parent.width - 1, bar.radius)
                            width: parent.width - 1 - x
                            height: parent.height
                            color: part.shade
                        }
                        // The line to the next one.
                        Rectangle {
                            x: parent.width - 1
                            width: 1
                            height: parent.height
                            color: Theme.color.secondaryGroupedBackground
                        }

                        Behavior on width {
                            NumberAnimation {
                                duration: Theme.motion.medium
                                easing.type: Theme.motion.easeOut
                            }
                        }
                    }
                }
            }
        }

        Label {
            objectName: "availableText"

            width: parent.width
            textStyle: Theme.type.subheadline
            color: row.storage.almostFull ? Theme.color.danger : Theme.color.secondaryLabel
            elide: Text.ElideRight
            text: row.storage.availableText
        }
    }
}
