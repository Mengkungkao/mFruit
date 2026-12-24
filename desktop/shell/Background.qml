// The desktop's background on one screen: the wallpaper, under every app and
// under the status bar and the dock, and on the first screen the home
// screen, which fades in with the bar and the dock (Entrance). Once drawn, it
// ends the session's splash; once they are in, it keeps a picture of the
// wallpaper for the next one. When a folder is open its name can be changed: the window then
// takes the keyboard when clicked.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

ShellWindow {
    id: root

    // Kept free at the top and the bottom: the status bar and the dock.
    property int barHeight: 0
    property int dockHeight: 0
    // Whether this screen has the home screen (the first one does).
    property bool showsHome: false
    // How the home screen comes in.
    required property Entrance entrance
    // Whether the home screen's icons have their pictures.
    readonly property bool loaded: !showsHome || (home.item !== null && (home.item as HomeScreen).loaded)

    signal searchRequested

    scope: "mfruit-shell-background"
    title: "mfruit-shell"
    layer: ShellWindow.BackgroundLayer
    edges: ShellWindow.TopEdge | ShellWindow.BottomEdge | ShellWindow.LeftEdge | ShellWindow.RightEdge
    exclusiveZone: -1
    keyboard: home.item && (home.item as HomeScreen).wantsKeyboard ? ShellWindow.OnDemandKeyboard
                                                                   : ShellWindow.NoKeyboard
    color: Theme.color.background

    Wallpaper {
        id: wallpaper

        anchors.fill: parent
    }

    // The session shows a picture of the wallpaper until the shell draws
    // (Splash). Once this background's first frame is on the screen the
    // picture can go. The first screen's background keeps a grab of the
    // wallpaper for the next session, once nothing is coming in that the
    // grab could hold up, and grabs again when its size changes or Dark Mode
    // changes the wallpaper.
    property bool drawn: false

    function keepWallpaper() {
        if (root.drawn && root.entrance.done && root.showsHome && wallpaper.width > 0 && wallpaper.height > 0)
            wallpaper.grabToImage(result => Splash.keep(result.image));
    }

    onWidthChanged: Qt.callLater(keepWallpaper)
    onHeightChanged: Qt.callLater(keepWallpaper)

    FirstFrame {
        window: root

        onDrawn: {
            Splash.end();
            root.drawn = true;
        }
    }

    Connections {
        target: root.entrance

        function onDoneChanged() {
            Qt.callLater(root.keepWallpaper);
        }
    }

    Connections {
        target: Theme

        function onDarkChanged() {
            Qt.callLater(root.keepWallpaper);
        }
    }

    Loader {
        id: home

        anchors.fill: parent
        active: root.showsHome
        opacity: root.entrance.opacity
        sourceComponent: HomeScreen {
            topInset: root.barHeight
            bottomInset: root.dockHeight
            onSearchRequested: root.searchRequested()
            Component.onCompleted: console.info("mfruit-shell: home screen on " + Screen.name)
        }
    }
}
