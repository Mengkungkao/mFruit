// AppIcon, Squircle and Glyph: icons in the hues with glyphs, sizes and a
// badge, icons filled with a picture, the squircle next to a plain rounded
// square, every glyph, and apps without a picture.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import "picture.js" as Picture

Column {
    spacing: Theme.space.xl

    SectionHeader {
        width: parent.width
        title: "App icons"
        subtitle: "AppIcon: a squircle, whose continuous corners start 1.53 × the radius along each side, filled "
                  + "with the app's picture or with a hue and a white glyph. A badge for something new; tap to see it press."
    }

    Flow {
        width: parent.width
        spacing: Theme.space.lg

        AppIcon {
            glyph: "bell"
            color: Theme.color.red
            gradientColor: Theme.color.pink
            label: "Alerts"
            badge: 3
        }
        AppIcon {
            glyph: "wifi"
            color: Theme.color.blue
            gradientColor: Theme.color.indigo
            label: "Network"
        }
        AppIcon {
            glyph: "bluetooth"
            color: Theme.color.cyan
            gradientColor: Theme.color.blue
            label: "Bluetooth"
        }
        AppIcon {
            glyph: "sun"
            color: Theme.color.yellow
            gradientColor: Theme.color.orange
            label: "Display"
        }
        AppIcon {
            glyph: "speaker"
            color: Theme.color.pink
            gradientColor: Theme.color.red
            label: "Sound"
        }
        AppIcon {
            glyph: "moon"
            color: Theme.color.indigo
            gradientColor: Theme.color.purple
            label: "Focus"
        }
        AppIcon {
            glyph: "search"
            color: Theme.color.gray
            gradientColor: Theme.color.brown
            label: "Search"
            badge: 120
        }
        AppIcon {
            glyph: "checkmark"
            color: Theme.color.green
            gradientColor: Theme.color.mint
            label: "A long app name"
        }
    }

    Label {
        textStyle: Theme.type.headline
        text: "Sizes"
    }

    Row {
        spacing: Theme.space.xl

        Repeater {
            model: [30, 44, 60, 76, 120]

            Caption {
                id: sized

                required property int modelData

                text: modelData + " px"

                AppIcon {
                    size: sized.modelData
                    glyph: "sun"
                    color: Theme.color.orange
                    gradientColor: Theme.color.red
                }
            }
        }
    }

    Label {
        textStyle: Theme.type.headline
        text: "Pictures"
    }

    // An app's picture is usually bigger than its icon: the whole of it
    // fills the squircle at every size, not its top left part.
    Row {
        spacing: Theme.space.xl

        Repeater {
            model: [30, 60, 120]

            Caption {
                id: pictured

                required property int modelData

                text: modelData + " px"

                AppIcon {
                    size: pictured.modelData
                    source: Picture.quadrants
                }
            }
        }
    }

    Label {
        textStyle: Theme.type.headline
        text: "Squircle and circular corners"
    }

    Row {
        spacing: Theme.space.xl

        Caption {
            text: "Squircle, radius 0.2237 × size"

            Squircle {
                width: 160
                height: 160
                color: Theme.color.secondaryGroupedBackground
                borderColor: Theme.color.label
                borderWidth: 2
            }
        }
        Caption {
            text: "Rectangle with the same radius"

            Rectangle {
                width: 160
                height: 160
                radius: width * Theme.radius.iconRatio
                color: Theme.color.secondaryGroupedBackground
                border.width: 2
                border.color: Theme.color.label
            }
        }
        Caption {
            text: "Both: the squircle starts its turn sooner"

            Item {
                width: 160
                height: 160

                Rectangle {
                    anchors.fill: parent
                    radius: width * Theme.radius.iconRatio
                    color: "transparent"
                    border.width: 2
                    border.color: Theme.color.tertiaryLabel
                }
                Squircle {
                    anchors.fill: parent
                    borderColor: Theme.color.accent
                    borderWidth: 2
                }
            }
        }
    }

    Label {
        textStyle: Theme.type.headline
        text: "Glyphs"
    }

    Glyph {
        id: glyphSet

        visible: false
    }

    Flow {
        width: parent.width
        spacing: Theme.space.lg

        Repeater {
            model: glyphSet.names

            Caption {
                id: named

                required property string modelData

                text: modelData

                Glyph {
                    name: named.modelData
                    size: 28
                }
            }
        }
    }

    Label {
        textStyle: Theme.type.headline
        text: "Without a picture"
    }

    // An app with no icon: the first letter of its name, on a hue the name
    // picks, so the same app always looks the same.
    Flow {
        width: parent.width
        spacing: Theme.space.lg

        Repeater {
            model: ["Marker Pen", "Gallery", "Session Probe", "thonny", "Écrit"]

            AppIcon {
                required property string modelData

                name: modelData
                label: modelData
            }
        }
    }
}
