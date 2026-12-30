// An app icon: a squircle filled with the app's picture, or with a colour
// and a white glyph, the app's name under it and, when there is something
// new, a badge. An app with neither a picture nor a glyph shows the first
// letter of its name, white on a colour that comes from the name, so each
// such app keeps its own. While its picture is being read an app has a plain
// tile: a letter that turns into a picture would flicker.
//
//     AppIcon { source: "file:///usr/share/icons/hicolor/256x256/apps/thonny.png"; label: "Thonny" }
//     AppIcon { glyph: "bell"; color: Theme.color.red; label: "Alerts"; badge: 3 }
//     AppIcon { source: Icons.url(app.icon); name: app.name }
//
// A list of many icons scrolls faster when their pictures come with the shape:
// with shaped, the source is asked for with ?shape=light or ?shape=dark after
// it, which the image providers of desktop/common know, and drawn as it is.
//
//     AppIcon { source: Icons.url(app.icon); shaped: true; name: app.name }
//
// It shrinks a little while pressed and emits clicked when tapped.
//
// Lists and home screens have many: what does not show is not made.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes

Item {
    id: root

    // The side of the squircle, in pixels.
    property int size: 60
    // A picture to fill the squircle with.
    property url source: ""
    // The source's provider can make it a squircle, hairline and all.
    property bool shaped: false
    // Without a picture: the background, from color at the top to
    // gradientColor at the bottom, and a glyph in the middle.
    property color color: Theme.color.gray
    property color gradientColor: color
    property string glyph: ""
    // The app's name, for the letter when there is neither a picture nor a
    // glyph. Not shown under the icon: that is label.
    property string name: ""
    property string label: ""
    property int badge: 0
    readonly property bool pressed: tap.pressed
    readonly property bool showsPicture: source.toString() !== "" && picture.status === Image.Ready
    // The picture is on its way.
    readonly property bool awaitsPicture: source.toString() !== "" && picture.status !== Image.Ready
                                          && picture.status !== Image.Error
    readonly property bool showsLetter: !showsPicture && !awaitsPicture && glyph === "" && letter !== ""
    readonly property string letter: name.trim().length > 0 ? name.trim().charAt(0).toLocaleUpperCase() : ""
    // The colour for the letter's background: one of eight hues, the same
    // for the same name.
    readonly property color nameColor: {
        const hues = [Theme.color.blue, Theme.color.indigo, Theme.color.purple, Theme.color.pink,
                      Theme.color.red, Theme.color.orange, Theme.color.green, Theme.color.teal];
        let hash = 0;
        for (let i = 0; i < name.length; i++)
            hash = (hash * 31 + name.charCodeAt(i)) % 65521;
        return hues[hash % hues.length];
    }

    // Nothing is drawn round or under the picture.
    readonly property bool comesShaped: shaped && source.toString() !== "" && picture.status !== Image.Error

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
            objectName: "picture"

            width: root.size
            height: root.size
            visible: root.shaped && root.showsPicture
            source: root.shaped && root.source.toString() !== ""
                    ? root.source + (Theme.dark ? "?shape=dark" : "?shape=light") : root.source
            sourceSize: Qt.size(2 * root.size, 2 * root.size)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
        }

        // Under the picture. One that is a squircle itself needs nothing.
        Loader {
            anchors.fill: parent
            sourceComponent: !root.comesShaped ? tile : root.awaitsPicture ? waits : null
        }

        // Until such a picture is there: a plain tile, which is cheap to draw.
        Component {
            id: waits

            Rectangle {
                objectName: "waits"
                radius: root.size * Theme.radius.iconRatio
                color: Theme.color.tertiaryFill
            }
        }

        Component {
            id: tile

            Squircle {
                id: shape
                objectName: "squircle"

                readonly property bool plain: root.awaitsPicture && root.glyph === ""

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
                        color: shape.plain ? Theme.color.tertiaryFill
                                           : root.showsLetter ? Qt.lighter(root.nameColor, 1.08) : root.color
                    }
                    GradientStop {
                        position: 1
                        color: shape.plain ? Theme.color.tertiaryFill
                                           : root.showsLetter ? Qt.darker(root.nameColor, 1.08) : root.gradientColor
                    }
                }
            }
        }

        // On top, never both: a picture's edge, or a glyph.
        Loader {
            // The edge is half a pixel in, the glyph in the middle on whole
            // pixels, as centerIn would have it.
            x: root.showsPicture ? 0.5 : Math.ceil(root.size / 2) - Math.ceil(width / 2)
            y: root.showsPicture ? 0.5 : Math.ceil(root.size / 2) - Math.ceil(height / 2)
            sourceComponent: !root.showsPicture ? (root.glyph !== "" ? glyphMark : null)
                                                : (root.shaped ? null : edge)
        }

        // A hairline round an app's picture, inside its edge: a light
        // picture keeps its outline on a light background, a dark one on a
        // dark background.
        Component {
            id: edge

            Squircle {
                objectName: "edge"
                width: root.size - 1
                height: root.size - 1
                borderColor: Theme.dark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(0, 0, 0, 0.12)
                borderWidth: 1
            }
        }

        // Glyphs are white on the hues, in light and in dark.
        Component {
            id: glyphMark

            Glyph {
                name: root.glyph
                size: Math.round(root.size * 0.55)
                color: "#ffffff"
                weight: 1.8
            }
        }

        Text {
            objectName: "letter"
            anchors.centerIn: parent
            visible: root.showsLetter
            text: root.letter
            color: "#ffffff"
            font.family: Theme.displayFontFamily
            font.pixelSize: Math.round(root.size * 0.5)
            font.weight: Font.DemiBold
        }

        // Pressed: darker.
        Loader {
            anchors.fill: parent
            active: root.pressed
            sourceComponent: Squircle {
                color: Theme.color.highlight
            }
        }

        Loader {
            x: root.size - width + Math.round(width / 3)
            y: -Math.round(height / 3)
            active: root.badge > 0
            sourceComponent: Rectangle {
                objectName: "badge"

                implicitWidth: Math.max(implicitHeight, count.implicitWidth + 2 * Theme.space.xs)
                implicitHeight: Math.max(20, Math.round(root.size / 3))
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
    }

    Loader {
        y: root.size + Theme.space.xxs
        width: root.width
        active: root.label !== ""
        sourceComponent: Label {
            textStyle: Theme.type.footnote
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            maximumLineCount: 1
            text: root.label
        }
    }

    TapHandler {
        id: tap

        onTapped: root.clicked()
    }
}
