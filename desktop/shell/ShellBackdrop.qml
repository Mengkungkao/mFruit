// The wallpaper blurred once, for the materials of one shell surface: give
// texture to MaterialRect, with the item's place on the screen. It blurs
// again when light and dark change, as the wallpaper does. Qt Quick's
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
    readonly property ShaderEffectSource texture: blur.item ? (blur.item as BlurredBackdrop).texture : null

    visible: false

    Wallpaper {
        id: wallpaper

        width: Screen.width
        height: Screen.height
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

    Connections {
        target: Theme

        function onDarkChanged() {
            if (blur.item)
                (blur.item as BlurredBackdrop).refresh();
        }
    }
}
