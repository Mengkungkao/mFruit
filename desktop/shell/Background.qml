// The desktop's background on one screen: the wallpaper, under every app and
// under the status bar and the dock, and on the first screen the home
// screen. When a folder is open its name can be changed: the window then
// takes the keyboard when clicked.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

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
        anchors.fill: parent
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
