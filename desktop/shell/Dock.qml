// The dock at the bottom of one screen: the shelf of apps (DockShelf), a
// little above the screen's edge, on the top layer.
//
// It reserves no room: maximised apps reach the bottom of the screen. While
// an app's window shows the shelf hides below the edge, and the pointer at
// the edge under it, or a finger there, brings it up over the app. With no
// window showing (the home screen) it stays; the home screen keeps its
// icons clear of it.
//
// The window is as wide as the screen and as tall as the shelf, the room
// above it and the gap under it, so the icons can grow, their names show and
// the shelf slide without the surface changing size. Only the shelf, and the
// grown icons while the pointer is on them, take the pointer (InputRegion);
// with the shelf hidden, a thin strip along the edge under it. The rest lets
// taps through to the apps under it.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

ShellWindow {
    id: root

    readonly property int screenWidth: Screen.width
    readonly property int screenHeight: Screen.height
    // Icons grow with the screen: 40 pixels on a 1080-line screen, from 32
    // to 44. The shelf is a little more, under a twentieth of the screen.
    // With more apps than fit across nine tenths of the screen, they get
    // smaller, down to 20.
    readonly property int screenIconSize: Math.max(32, Math.min(44, Math.round(screenHeight * 0.037)))
    readonly property int iconSize: Math.max(20, Math.min(screenIconSize,
                                                          Math.floor(screenWidth * 0.9 / (DockApps.count * 1.1 + 0.4))))
    // The shelf floats this far above the screen's bottom edge.
    readonly property int gap: Theme.space.xs
    // The whole dock, from the screen's bottom edge: what the home screen
    // keeps clear of.
    readonly property int dockHeight: shelf.shelfHeight + gap

    scope: "mfruit-shell-dock"
    title: "mfruit-shell dock"
    layer: ShellWindow.TopLayer
    edges: ShellWindow.BottomEdge
    exclusiveZone: 0
    width: screenWidth
    height: shelf.implicitHeight

    // The wallpaper, blurred once, under the material.
    ShellBackdrop {
        id: blurred
    }

    DockShelf {
        id: shelf

        width: parent.width
        height: implicitHeight
        model: DockApps
        iconSize: root.iconSize
        bottomGap: root.gap
        autoHide: Windows.showing
        backdrop: blurred.texture
        // Where the window is on the screen: in the middle, at the bottom.
        screenPosition: Qt.point((root.screenWidth - root.width) / 2, root.screenHeight - root.height)

        onActivated: index => DockApps.activate(index)
    }

    InputRegion {
        window: root
        rect: shelf.inputRect
    }

    Connections {
        target: shelf

        function onShownChanged() {
            console.info("mfruit-shell: dock " + (shelf.shown ? "shown" : "hidden") + " on " + Screen.name);
        }
    }

    Component.onCompleted: console.info("mfruit-shell: dock on " + Screen.name + ", " + dockHeight + " pixels tall")
}
