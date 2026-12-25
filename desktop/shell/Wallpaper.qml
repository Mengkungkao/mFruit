// The wallpaper: the picture the person chose in Settings (Appearance), or,
// with none, a soft gradient from the theme's background into its accent.
// The background draws it; the status bar and the dock blur a copy once
// (BlurredBackdrop) and show the part under them.
//
// A picture is decoded on another thread, no larger than it is shown, and
// covers everything, its middle in the middle. The one before stays until it
// is there; one that cannot be read leaves the gradient.
import QtQuick
import MFruit
import MFruit.Shell

Rectangle {
    id: root

    property url picture: Appearance.wallpaper
    property bool ownPicture: Appearance.ownPicture
    // How large to decode it, in pixels: the screen, unless told otherwise.
    property size pictureSize: Qt.size(Math.ceil(Screen.width * Screen.devicePixelRatio),
                                       Math.ceil(Screen.height * Screen.devicePixelRatio))
    // How much of the theme's background to lay over a photo of the person's,
    // 0 to 1, for text that will be on it.
    property real veil: 0
    // Whether a picture shows, and whether nothing is being loaded.
    property bool showsPicture: false
    readonly property bool settled: image.status !== Image.Loading
    readonly property size decodedSize: Qt.size(image.implicitWidth, image.implicitHeight)
    // What text on it has behind it (HomeLabel.Backing).
    readonly property int backing: !showsPicture ? HomeLabel.Gradient
                                                 : ownPicture ? HomeLabel.Photo : HomeLabel.Drawing

    // It looks different now: a blurred copy is out of date.
    signal redrawn

    onVeilChanged: redrawn()
    onBackingChanged: redrawn()

    gradient: Gradient {
        GradientStop { position: 0; color: Theme.color.secondaryBackground }
        GradientStop {
            position: 1
            color: Qt.tint(Theme.color.secondaryBackground,
                           Qt.rgba(Theme.color.accent.r, Theme.color.accent.g, Theme.color.accent.b, 0.35))
        }
    }

    Connections {
        target: Theme

        function onDarkChanged() {
            root.redrawn();
        }
        function onAccentChanged() {
            root.redrawn();
        }
    }

    Image {
        id: image

        anchors.fill: parent
        visible: root.showsPicture
        // Not before the size is known: it would be decoded whole.
        source: root.pictureSize.width > 0 && root.pictureSize.height > 0 ? root.picture : ""
        sourceSize: root.pictureSize
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        retainWhileLoading: true
        onStatusChanged: {
            if (status === Image.Loading)
                return;
            root.showsPicture = status === Image.Ready;
            root.redrawn();
        }
    }

    Rectangle {
        anchors.fill: parent
        visible: root.showsPicture && root.ownPicture && root.veil > 0
        color: Theme.color.background
        opacity: root.veil
    }
}
