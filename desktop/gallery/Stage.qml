// A small screen inside the Gallery, for the components that cover a whole
// window or sit on the wallpaper: rounded, clipped, with a hairline edge.
// With wallpaper set it shows the sample wallpaper and blurs it once, and
// backdrop is the blurred picture for MaterialRect and friends.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Item {
    id: stage

    property bool wallpaper: false
    readonly property Item backdrop: blurLoader.item ? (blurLoader.item as BlurredBackdrop).texture : null
    // What the stage shows, on top of its background.
    default property alias content: screen.data

    clip: true

    Rectangle {
        anchors.fill: parent
        radius: Theme.radius.panel
        color: Theme.color.groupedBackground
        visible: !stage.wallpaper
    }

    Loader {
        id: wallpaperLoader

        anchors.fill: parent
        active: stage.wallpaper
        sourceComponent: Wallpaper {}
    }

    Loader {
        id: blurLoader

        active: wallpaperLoader.item !== null
        sourceComponent: BlurredBackdrop {
            source: wallpaperLoader.item as Item
        }
    }

    Item {
        id: screen

        anchors.fill: parent
    }

    Rectangle {
        anchors.fill: parent
        radius: Theme.radius.panel
        color: "transparent"
        border.width: 1
        border.color: Theme.color.separator
    }
}
