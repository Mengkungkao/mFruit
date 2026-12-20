// The spacing steps, all on the 4-pixel grid, and the two named sizes.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Column {
    spacing: Theme.space.xl

    SectionHeader {
        width: parent.width
        title: "Spacing"
        subtitle: "Every gap, margin and padding is a multiple of " + Theme.space.unit + " pixels."
    }

    Rectangle {
        width: parent.width
        height: steps.height + 2 * Theme.space.xs
        radius: Theme.radius.card
        color: Theme.color.secondaryGroupedBackground

        Column {
            id: steps

            y: Theme.space.xs
            width: parent.width

            Repeater {
                model: Theme.space.steps

                Item {
                    id: step

                    required property int index
                    required property var modelData

                    width: steps.width
                    height: Theme.space.touchTarget + Theme.space.xs

                    Label {
                        x: Theme.space.md
                        width: 72
                        anchors.verticalCenter: parent.verticalCenter
                        textStyle: Theme.type.body
                        emphasized: true
                        text: step.modelData.name
                    }
                    Label {
                        x: 96
                        width: 48
                        anchors.verticalCenter: parent.verticalCenter
                        textStyle: Theme.type.footnote
                        color: Theme.color.secondaryLabel
                        text: step.modelData.value
                    }
                    Rectangle {
                        x: 152
                        anchors.verticalCenter: parent.verticalCenter
                        width: step.modelData.value
                        height: step.modelData.value
                        radius: 2
                        color: Theme.color.accent
                    }
                    Rectangle {
                        x: 216
                        anchors.verticalCenter: parent.verticalCenter
                        width: step.modelData.value * 8
                        height: 8
                        radius: 2
                        color: Theme.color.fill
                    }
                    Rectangle {
                        visible: step.index > 0
                        x: Theme.space.md
                        width: parent.width - Theme.space.md
                        height: 1
                        color: Theme.color.separator
                    }
                }
            }
        }
    }

    Row {
        spacing: Theme.space.xl

        Column {
            spacing: Theme.space.xs

            Label {
                textStyle: Theme.type.headline
                text: "margin  " + Theme.space.margin
            }
            Rectangle {
                width: 240
                height: 120
                radius: Theme.radius.card
                color: Theme.color.secondaryGroupedBackground

                Rectangle {
                    anchors.fill: parent
                    anchors.margins: Theme.space.margin
                    radius: Theme.radius.xs
                    color: "transparent"
                    border.width: 1
                    border.color: Theme.color.accent
                }
            }
            Label {
                textStyle: Theme.type.footnote
                color: Theme.color.secondaryLabel
                text: "Between a screen's edge and its content."
            }
        }
        Column {
            spacing: Theme.space.xs

            Label {
                textStyle: Theme.type.headline
                text: "touchTarget  " + Theme.space.touchTarget
            }
            Rectangle {
                width: 240
                height: 120
                radius: Theme.radius.card
                color: Theme.color.secondaryGroupedBackground

                Rectangle {
                    anchors.centerIn: parent
                    width: Theme.space.touchTarget
                    height: Theme.space.touchTarget
                    radius: Theme.radius.control
                    color: Theme.color.tertiaryFill
                    border.width: 1
                    border.color: Theme.color.accent

                    Rectangle {
                        anchors.centerIn: parent
                        width: 20
                        height: 20
                        radius: Theme.radius.pill
                        color: Theme.color.accent
                    }
                }
            }
            Label {
                textStyle: Theme.type.footnote
                color: Theme.color.secondaryLabel
                text: "The smallest thing a finger or pointer has to hit."
            }
        }
    }
}
