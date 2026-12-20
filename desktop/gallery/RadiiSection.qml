// The corner radii, and which surfaces use which.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Column {
    spacing: Theme.space.xl

    SectionHeader {
        width: parent.width
        title: "Radii"
        subtitle: "Corner radii in pixels. Surfaces of the same kind use the same named radius."
    }

    Flow {
        width: parent.width
        spacing: Theme.space.md

        Repeater {
            model: Theme.radius.steps

            Column {
                id: step

                required property var modelData

                spacing: Theme.space.xs

                Rectangle {
                    width: step.modelData.name === "pill" ? 168 : 96
                    height: step.modelData.name === "pill" ? 48 : 96
                    radius: step.modelData.value
                    color: Theme.color.secondaryGroupedBackground
                    border.width: 2
                    border.color: Theme.color.accent
                }
                Label {
                    textStyle: Theme.type.footnote
                    emphasized: true
                    text: step.modelData.name
                }
                Label {
                    textStyle: Theme.type.caption1
                    color: Theme.color.secondaryLabel
                    text: step.modelData.name === "pill" ? "half the height" : step.modelData.value
                }
            }
        }
    }

    Label {
        textStyle: Theme.type.headline
        text: "Named radii"
    }

    Flow {
        width: parent.width
        spacing: Theme.space.md

        Repeater {
            model: [
                { name: "control", value: Theme.radius.control, w: 136, h: 44, use: "Buttons, fields" },
                { name: "card", value: Theme.radius.card, w: 200, h: 120, use: "List groups, banners" },
                { name: "panel", value: Theme.radius.panel, w: 200, h: 120, use: "Dock, Control Centre" },
                { name: "sheet", value: Theme.radius.sheet, w: 240, h: 160, use: "Sheets, alerts" }
            ]

            Column {
                id: named

                required property var modelData

                spacing: Theme.space.xs

                Rectangle {
                    width: named.modelData.w
                    height: named.modelData.h
                    radius: named.modelData.value
                    color: Theme.color.secondaryGroupedBackground
                    border.width: 1
                    border.color: Theme.color.separator
                }
                Label {
                    textStyle: Theme.type.footnote
                    emphasized: true
                    text: named.modelData.name + "  " + named.modelData.value
                }
                Label {
                    textStyle: Theme.type.caption1
                    color: Theme.color.secondaryLabel
                    text: named.modelData.use
                }
            }
        }

        Column {
            spacing: Theme.space.xs

            Rectangle {
                width: 120
                height: 120
                radius: width * Theme.radius.iconRatio
                gradient: Gradient {
                    GradientStop {
                        position: 0
                        color: Theme.color.orange
                    }
                    GradientStop {
                        position: 1
                        color: Theme.color.red
                    }
                }
            }
            Label {
                textStyle: Theme.type.footnote
                emphasized: true
                text: "iconRatio  " + Theme.radius.iconRatio
            }
            Label {
                textStyle: Theme.type.caption1
                color: Theme.color.secondaryLabel
                text: "App icons: radius = size × ratio"
            }
        }
    }
}
