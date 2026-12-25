// A small picture of the desktop, light or dark, whatever is in use now: a
// wallpaper, and over it, with chrome, the status bar, a window and the
// dock. Without a picture the wallpaper is the gradient into the accent, as
// the shell draws it.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Item {
    id: preview

    required property bool dark
    property url picture: ""
    property bool chrome: false
    readonly property Colors colors: dark ? Theme.darkColors : Theme.lightColors
    readonly property color accent: colors.accent
    readonly property color bar: Qt.alpha(colors.background, 0.65)
    readonly property bool showsPicture: image.status === Image.Ready

    implicitWidth: 184
    implicitHeight: Math.round(width * 0.625)

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop {
                position: 0
                color: preview.colors.secondaryBackground
            }
            GradientStop {
                position: 1
                color: Qt.tint(preview.colors.secondaryBackground, Qt.alpha(preview.accent, 0.35))
            }
        }
    }

    Image {
        id: image

        anchors.fill: parent
        source: width > 0 ? preview.picture : ""
        // Decoded this small, off the window's thread. Not at every size the
        // tile has while the window is resized: a little larger will do.
        sourceSize: Qt.size(400, 250)
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        retainWhileLoading: true
        visible: preview.picture.toString() !== ""
    }

    Item {
        anchors.fill: parent
        visible: preview.chrome

        // The status bar.
        Rectangle {
            width: parent.width
            height: Math.round(parent.height * 0.075)
            color: preview.bar
        }
        // A window with some text, and a button in the accent colour.
        Rectangle {
            x: Math.round(parent.width * 0.16)
            y: Math.round(parent.height * 0.2)
            width: Math.round(parent.width * 0.68)
            height: Math.round(parent.height * 0.56)
            radius: 5
            color: preview.colors.background
            border.width: 1
            border.color: preview.colors.separator

            Column {
                x: Math.round(parent.width * 0.08)
                anchors.verticalCenter: parent.verticalCenter
                spacing: Math.round(parent.height * 0.12)

                Repeater {
                    model: [0.5, 0.8, 0.7]

                    delegate: Rectangle {
                        required property real modelData

                        width: Math.round(preview.width * 0.68 * modelData)
                        height: Math.max(2, Math.round(preview.height * 0.035))
                        radius: height / 2
                        color: preview.colors.tertiaryLabel
                    }
                }
                Rectangle {
                    width: Math.round(preview.width * 0.2)
                    height: Math.max(4, Math.round(preview.height * 0.075))
                    radius: height / 2
                    color: preview.accent
                }
            }
        }
        // The dock.
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            y: Math.round(parent.height * 0.84)
            width: Math.round(parent.width * 0.48)
            height: Math.round(parent.height * 0.12)
            radius: height * 0.4
            color: preview.bar
        }
    }

    // An edge, where the wallpaper is as the card.
    Rectangle {
        anchors.fill: parent
        color: "transparent"
        border.width: 1
        border.color: Theme.color.separator
    }
}
