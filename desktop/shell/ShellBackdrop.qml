// The wallpaper blurred once, for the materials of one shell surface: give
// texture to MaterialRect, with the item's place on the screen. It blurs
// again when the wallpaper changes, with light and dark or the accent too. A
// photo of the person's is brought nearer to the scheme's background, so that
// text on the panels can be read whatever is in it. Qt Quick's
// software renderer cannot blur: there texture is null and MaterialRect
// draws the material's plain colour.
//
// active false makes nothing: a panel that has not opened yet need not blur.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Item {
    id: root

    property bool active: true
    // The wallpaper has its picture.
    readonly property alias settled: wallpaper.settled
    readonly property ShaderEffectSource texture: blur.item ? (blur.item as BlurredBackdrop).texture : null

    visible: false

    Wallpaper {
        id: wallpaper

        width: Screen.width
        height: Screen.height
        // Blurred, a quarter of the size looks the same.
        pictureSize: Qt.size(Math.ceil(Screen.width / 4), Math.ceil(Screen.height / 4))
        veil: 0.5
        onRedrawn: {
            if (blur.item)
                (blur.item as BlurredBackdrop).refresh();
        }
    }

    Loader {
        id: blur

        // Once the window draws, and not with the software renderer. The
        // Loader asks: GraphicsInfo is attached to items, not windows.
        active: root.active && GraphicsInfo.api !== GraphicsInfo.Unknown && GraphicsInfo.api !== GraphicsInfo.Software
        sourceComponent: BlurredBackdrop {
            source: wallpaper
        }
    }
}
