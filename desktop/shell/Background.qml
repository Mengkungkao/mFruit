// The desktop's background on one screen: the wallpaper, under every app and
// under the status bar and the dock, and the home screen on it. They come
// out of black with the bar and the dock (Entrance). It is on the bottom
// layer, where the dock is too, made after it and so over it, and not on the
// background layer: there, the desktop that PCManFM draws by itself when a
// screen comes or goes would cover it. A
// folder that is open has a window of its own (HomeFolder), so this one never
// takes the keyboard.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

ShellWindow {
    id: root

    // Kept free at the top and the bottom: the status bar and the dock.
    property int barHeight: 0
    property int dockHeight: 0
    property alias iconScale: home.iconScale
    // How it comes in.
    required property Entrance entrance
    // Whether the wallpaper and the home screen's icons have their pictures.
    readonly property bool loaded: wallpaper.settled && home.loaded
    readonly property alias homeScreen: home

    signal searchRequested

    scope: "mfruit-shell-background"
    title: "mfruit-shell"
    layer: ShellWindow.BottomLayer
    edges: ShellWindow.TopEdge | ShellWindow.BottomEdge | ShellWindow.LeftEdge | ShellWindow.RightEdge
    exclusiveZone: -1
    color: Theme.color.background

    Wallpaper {
        id: wallpaper

        anchors.fill: parent
    }

    // Whether the first frame is on the screen.
    readonly property alias drawn: firstFrame.done

    FirstFrame {
        id: firstFrame

        window: root
    }

    HomeScreen {
        id: home

        anchors.fill: parent
        topInset: root.barHeight
        bottomInset: root.dockHeight
        backing: wallpaper.backing
        onSearchRequested: root.searchRequested()
        Component.onCompleted: console.info("mfruit-shell: home screen on " + Screen.name)
    }

    // The black it comes out of (Entrance).
    Rectangle {
        anchors.fill: parent
        color: "black"
        opacity: root.entrance.cover
        visible: opacity > 0
    }
}
