// The menu of an app in the dock, or on the home screen, on a surface of its
// own on the overlay layer over one whole screen, taking the keyboard while
// it shows: the card (DockMenuPanel) at the app's icon. A click beside the
// card closes it and goes no further.
//
// It follows the app while it is open (DockApps.describe) and goes with it.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit.Shell

ShellWindow {
    id: root

    property int barHeight: 0
    // The screen it was made for (StatusBar.screenName).
    required property string screenName
    // The app's key in DockApps, or its desktop file ID on the home screen.
    property string key: ""
    // Opened from the dock, which then stays while the menu is open.
    property bool fromDock: false
    readonly property bool dockStays: fromDock && (visible || asking.running)
    property bool opened: false

    // Opens it for an app whose icon is at `anchor` on this screen. Whether
    // the app can be terminated, systemd says in a moment: the menu waits
    // for that, so that it does not grow under the pointer, but not long.
    function open(key: string, anchor: rect, touch: bool, fromDock: bool) {
        close();
        root.key = key;
        root.fromDock = fromDock;
        panel.anchor = anchor;
        panel.touch = touch || Windows.isBuiltIn(screenName);
        panel.canTerminate = false;
        opened = true;
        asking.restart();
        DockApps.askTerminable(DockApps.describe(key).desktopId ?? "");
    }
    function show() {
        asking.stop();
        if (!panel.app.windows)
            return;
        visible = true;
        panel.begin();
        console.debug(log, "dock menu: " + key + ": " + panel.entries.map(one => one.text).filter(text => text !== "").join(", "));
    }
    function close() {
        asking.stop();
        if (!visible)
            return;
        visible = false;
        console.debug(log, "dock menu: closed");
    }

    function act(action: string, window: int) {
        const id = panel.app.desktopId;
        console.debug(log, "dock menu: " + action + " " + key);
        switch (action) {
        case "window": Windows.activateWindow(window); break;
        case "open": DockApps.open(key); break;
        case "minimize": DockApps.minimize(key); break;
        case "fullScreen": DockApps.setFullScreen(key, true); break;
        case "window again": DockApps.setFullScreen(key, false); break;
        case "pin": DockApps.pin(id); break;
        case "unpin": DockApps.unpin(id); break;
        case "quit": DockApps.quit(key); break;
        case "terminate": DockApps.terminate(id); break;
        }
    }

    scope: "mfruit-shell-dock-menu"
    title: "mfruit-shell dock menu"
    layer: ShellWindow.OverlayLayer
    edges: ShellWindow.TopEdge | ShellWindow.BottomEdge | ShellWindow.LeftEdge | ShellWindow.RightEdge
    exclusiveZone: -1
    keyboard: ShellWindow.ExclusiveKeyboard
    visible: false

    LoggingCategory {
        id: log

        name: "mfruit.shell.dock"
        defaultLogLevel: LoggingCategory.Info
    }

    Timer {
        id: asking

        interval: 250
        onTriggered: root.show()
    }

    Connections {
        target: DockApps
        enabled: asking.running

        function onTerminable(desktopId: string, can: bool) {
            if (desktopId !== panel.app.desktopId)
                return;
            panel.canTerminate = can;
            root.show();
        }
    }

    ShellBackdrop {
        id: blurred

        active: root.opened
    }

    DockMenuPanel {
        id: panel

        anchors.fill: parent
        topInset: root.barHeight
        backdrop: blurred.texture
        app: {
            void DockApps.revision;
            return root.key === "" ? {} : DockApps.describe(root.key);
        }
        onDismissed: root.close()
        onChosen: (action, window) => {
            // First: what it does may bring another window forward.
            root.close();
            root.act(action, window);
        }
    }
}
