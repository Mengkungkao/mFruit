// An open folder of the home screen, on a surface of its own on the top
// layer: in front of the apps' windows, which dim, as the dock comes in
// front of them. The home screen is under every window, so a folder opened
// there would be behind them. The folder is the home screen's own
// (FolderView), which has all it needs; this gives it the window to show in,
// and says when that can be seen.
//
// The window is there only while a folder is open or fades away. It takes
// the keyboard while the folder is open, for Escape and for the folder's
// name; from the moment it closes, keys and taps go to what is under it.
//
// Its exclusive zone is 0: the compositor keeps it clear of the status bar,
// which stays in reach, and of the on-screen keyboard while that shows.
import QtQuick
import MFruit.Shell

ShellWindow {
    id: root

    // The desktop's background on this screen, which has the home screen on
    // the first one.
    required property Background background
    readonly property HomeScreen home: background.homeScreen
    readonly property bool open: home !== null && home.openFolder !== ""
    // Whether the window is on the screen: its first frame has gone out since
    // it was shown.
    property bool drawn: false
    property double askedAt: 0

    function close() {
        if (home)
            home.closeFolder();
    }

    scope: "mfruit-shell-folder"
    title: "mfruit-shell folder"
    layer: ShellWindow.TopLayer
    edges: ShellWindow.TopEdge | ShellWindow.BottomEdge | ShellWindow.LeftEdge | ShellWindow.RightEdge
    exclusiveZone: 0
    keyboard: open ? ShellWindow.ExclusiveKeyboard : ShellWindow.NoKeyboard
    visible: home !== null && home.folderShown

    onOpenChanged: {
        if (open)
            askedAt = Date.now();
        else
            console.debug(log, "folder: closed");
    }
    onVisibleChanged: {
        if (!visible) {
            drawn = false;
            console.debug(log, "folder: gone");
        }
    }
    onFrameSwapped: {
        if (visible && !drawn) {
            drawn = true;
            console.debug(log, "folder: shown in " + (Date.now() - askedAt) + " ms");
        }
    }

    LoggingCategory {
        id: log

        name: "mfruit.shell.home"
        defaultLogLevel: LoggingCategory.Info
    }

    Item {
        id: layer

        anchors.fill: parent
    }

    Binding {
        target: root.home
        property: "folderLayer"
        value: layer
        when: root.home !== null
    }
    Binding {
        target: root.home
        property: "folderReady"
        value: root.drawn
        when: root.home !== null
    }

    InputRegion {
        window: root
        active: root.open
    }
}
