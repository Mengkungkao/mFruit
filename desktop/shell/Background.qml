// The desktop's background on one screen: the wallpaper, under every app and
// under the status bar and the dock, and on the first screen the home
// screen. Once drawn, it ends the session's splash and keeps a picture of the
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
    // (Splash). A grab of the wallpaper is made at the next frame and comes
    // back once that frame is drawn: then this background is on the screen
    // and the picture can go. The first screen's background keeps the grab
    // for the next session, and grabs again when Dark Mode changes the
    // wallpaper.
    property bool drawn: false
    readonly property bool sized: wallpaper.width > 0 && wallpaper.height > 0

    function grabWallpaper() {
        if (!root.sized)
            return;
        wallpaper.grabToImage(result => {
            if (!root.drawn) {
                root.drawn = true;
                Splash.end();
            }
            if (root.showsHome)
                Splash.keep(result.image);
        });
    }

    onSizedChanged: {
        if (sized && !drawn)
            Qt.callLater(grabWallpaper);
    }

    Connections {
        target: Theme
        enabled: root.drawn

        function onDarkChanged() {
            Qt.callLater(root.grabWallpaper);
        }
    }

    Loader {
        id: home

        anchors.fill: parent
        active: root.showsHome
        sourceComponent: HomeScreen {
            topInset: root.barHeight
            bottomInset: root.dockHeight
            onSearchRequested: root.searchRequested()
            Component.onCompleted: console.info("mfruit-shell: home screen on " + Screen.name)
        }
    }
}
