// What is behind the lock screen: the person's wallpaper, or the login
// screen's gradient when they have none or it cannot be read.
//
//     LockBackdrop { picture: screen.wallpaper; soft: screen.reveal }
//
// soft blurs it, 0 to 1, for what is typed over it. The picture is blurred
// once, when it is there, and that copy fades in over it: a blur for every
// frame is too slow on a Raspberry Pi. A veil gives white text its contrast
// on any picture.
import QtQuick
import MFruit

Item {
    id: backdrop

    property url picture
    property real soft: 0
    readonly property bool showsPicture: image.status === Image.Ready

    Item {
        id: sharp

        anchors.fill: parent
        // Nothing of it is seen then.
        visible: !(blurred.visible && blurred.opacity === 1)

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0; color: Theme.color.background }
                GradientStop { position: 1; color: Qt.darker(Theme.color.accent, 3) }
            }
        }
        // Read on another thread, and no larger than it is shown.
        Image {
            id: image

            objectName: "wallpaper"
            anchors.fill: parent
            visible: backdrop.showsPicture
            source: width > 0 && height > 0 ? backdrop.picture : ""
            sourceSize: Qt.size(Math.ceil(width * Screen.devicePixelRatio), Math.ceil(height * Screen.devicePixelRatio))
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            onStatusChanged: {
                if (status === Image.Ready)
                    copy.refresh();
            }
        }
    }

    BlurredBackdrop {
        id: copy

        source: sharp
    }

    ShaderEffect {
        id: blurred

        // Its default shader draws the property of this name.
        property variant source: copy.texture

        anchors.fill: parent
        // Qt Quick's software renderer has no shaders: it stays sharp there.
        visible: backdrop.showsPicture && GraphicsInfo.api !== GraphicsInfo.Software
        // Never quite gone: it is blurred before a finger pulls it in, and not
        // while it does.
        opacity: Math.max(0.01, backdrop.soft)
    }

    Rectangle {
        objectName: "veil"
        anchors.fill: parent
        visible: backdrop.showsPicture
        color: "black"
        opacity: Theme.highContrast ? 0.7 : 0.3 + 0.2 * backdrop.soft
    }
}
