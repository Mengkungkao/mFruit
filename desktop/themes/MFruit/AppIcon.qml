// An app icon: a squircle filled with the app's picture, or with a colour
// and a white glyph, the app's name under it and, when there is something
// new, a badge.
//
//     AppIcon { source: "file:///usr/share/icons/hicolor/256x256/apps/thonny.png"; label: "Thonny" }
//     AppIcon { glyph: "bell"; color: Theme.color.red; label: "Alerts"; badge: 3 }
//
// It shrinks a little while pressed and emits clicked when tapped.
import QtQuick
import QtQuick.Shapes

Item {
    id: root

    // The side of the squircle, in pixels.
    property int size: 60
    // A picture to fill the squircle with.
    property url source: ""
    // Without a picture: the background, from color at the top to
    // gradientColor at the bottom, and a glyph in the middle.
    property color color: Theme.color.gray
    property color gradientColor: color
    property string glyph: ""
    property string label: ""
    property int badge: 0
    readonly property bool pressed: tap.pressed
    readonly property bool showsPicture: source.toString() !== "" && picture.status === Image.Ready

    signal clicked

    implicitWidth: label !== "" ? size + 2 * Theme.space.md : size
    implicitHeight: size + (label !== "" ? Theme.space.xxs + Theme.type.footnote.lineHeight : 0)

    Accessible.role: Accessible.Button
    Accessible.name: label

    Item {
        id: icon

        x: (root.width - root.size) / 2
        width: root.size
        height: root.size
        scale: root.pressed ? 0.92 : 1

        Behavior on scale {
            Spring {
                preset: Theme.motion.snappy
                epsilon: 0.001
            }
        }

        Image {
            id: picture

            width: root.size
            height: root.size
            visible: false
            source: root.source
            sourceSize: Qt.size(2 * root.size, 2 * root.size)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
        }

        Squircle {
            id: shape

            anchors.fill: parent
            color: root.color
            gradient: root.showsPicture ? null : fade
            fillItem: root.showsPicture ? picture : null

            LinearGradient {
                id: fade

                x1: 0
                y1: 0
                x2: 0
                y2: root.size
                GradientStop {
                    position: 0
                    color: root.color
                }
                GradientStop {
                    position: 1
                    color: root.gradientColor
                }
            }
        }

        // Glyphs are white on the hues, in light and in dark.
        Glyph {
            anchors.centerIn: parent
            visible: !root.showsPicture && root.glyph !== ""
            name: root.glyph
            size: Math.round(root.size * 0.55)
            color: "#ffffff"
            weight: 1.8
        }

        // Pressed: darker.
        Squircle {
            anchors.fill: parent
            visible: root.pressed
            color: Theme.color.highlight
        }

        Rectangle {
            id: badgeItem
            objectName: "badge"

            visible: root.badge > 0
            x: root.size - width + Math.round(width / 3)
            y: -Math.round(height / 3)
            width: Math.max(height, count.implicitWidth + 2 * Theme.space.xs)
            height: Math.max(20, Math.round(root.size / 3))
            radius: Theme.radius.pill
            color: Theme.color.red

            Label {
                id: count

                anchors.centerIn: parent
                textStyle: Theme.type.caption2
                emphasized: true
                color: "#ffffff"
                text: root.badge > 99 ? "99+" : root.badge
            }
        }
    }

    Label {
        y: root.size + Theme.space.xxs
        width: root.width
        visible: root.label !== ""
        textStyle: Theme.type.footnote
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
        maximumLineCount: 1
        text: root.label
    }

    TapHandler {
        id: tap

        onTapped: root.clicked()
    }
}
