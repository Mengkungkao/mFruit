// An app dragged from the dock, on a surface of its own on the overlay layer
// over one whole screen: the icon under the pointer, over the dock, the home
// screen and the apps' windows alike. The dock's own surface is no taller
// than its grown icons, so it could not show it farther up.
//
// The press began on the dock, so the compositor sends it all the moves; this
// takes no input. Over the home screen it says where the app is, so that the
// icons there make room, and hands it over when it is let go; over an app in
// full screen it only leaves the dock. Let go, the icon goes to its place.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

ShellWindow {
    id: root

    required property HomeScreen home
    // The shelf it comes from: the dock's on the desktop, or the one in front.
    property DockShelf shelf: null
    property bool drawn: false
    // Where the icon's middle is, on the screen.
    property point at: Qt.point(0, 0)
    // Where the home screen wants it, or null.
    property var target: null
    property bool gone: false

    signal started

    function begin(from: DockShelf) {
        finish();
        shelf = from;
        icon.source = Icons.url(from.dragIcon);
        icon.name = from.dragName;
        visible = true;
        console.debug(log, "dock: dragging " + from.dragKey);
        started();
    }

    function follow() {
        if (!shelf)
            return;
        at = Qt.point(shelf.screenPosition.x + shelf.dragPoint.x, shelf.screenPosition.y + shelf.dragPoint.y);
        home.incomingPoint = at;
        home.incoming = !shelf.overShelf && shelf.dragPinned && onScreen() && Windows.showingOn(Screen.name) !== Windows.Maximised;
    }

    function onScreen(): bool {
        return at.x >= 0 && at.y >= 0 && at.x < Screen.width && at.y < Screen.height;
    }

    // Let go off the shelf. Beyond this screen it goes back to its place.
    function takeOut(key: string) {
        if (!onScreen())
            return;
        target = home.incoming ? home.receive(key) : null;
        if (target)
            home.arriving = key;
        else
            DockApps.unpin(key);
        gone = true;
        console.debug(log, "dock: " + key + " taken out");
    }

    // The apps are in their new places: the icon goes to its own.
    function land(key: string) {
        home.incoming = false;
        if (!shelf || !drawn) {
            finish();
            return;
        }
        const index = gone ? -1 : shelf.indexOf(key);
        flight.from = at;
        if (target) {
            flight.to = target;
        } else if (index >= 0) {
            const centre = shelf.iconCentre(index);
            flight.to = Qt.point(shelf.screenPosition.x + centre.x, shelf.screenPosition.y + centre.y);
        } else {
            flight.to = at;
        }
        flight.fades = !target && index < 0;
        flight.start();
    }

    function finish() {
        flight.stop();
        if (shelf) {
            shelf.landingKey = "";
            shelf.carried = false;
        }
        home.incoming = false;
        home.arriving = "";
        shelf = null;
        target = null;
        gone = false;
        icon.opacity = 1;
        icon.grown = 1.1;
        visible = false;
    }

    scope: "mfruit-shell-dock-drag"
    title: "mfruit-shell dock drag"
    layer: ShellWindow.OverlayLayer
    edges: ShellWindow.TopEdge | ShellWindow.BottomEdge | ShellWindow.LeftEdge | ShellWindow.RightEdge
    exclusiveZone: -1
    visible: false

    onVisibleChanged: {
        if (!visible)
            drawn = false;
    }
    onFrameSwapped: {
        if (visible && !drawn) {
            drawn = true;
            if (shelf)
                shelf.carried = true;
        }
    }

    LoggingCategory {
        id: log

        name: "mfruit.shell.dock"
        defaultLogLevel: LoggingCategory.Info
    }

    AppIcon {
        id: icon

        property real grown: 1.1

        size: root.shelf ? root.shelf.iconSize : 48
        x: root.at.x - width / 2
        y: root.at.y - height / 2
        scale: grown
    }

    ParallelAnimation {
        id: flight

        property point from
        property point to
        property bool fades: false

        onFinished: root.finish()

        PropertyAnimation {
            target: root
            property: "at"
            from: flight.from
            to: flight.to
            duration: Theme.motion.fast
            easing.type: Theme.motion.easeOut
        }
        NumberAnimation {
            target: icon
            property: "grown"
            to: 1
            duration: Theme.motion.fast
            easing.type: Theme.motion.easeOut
        }
        NumberAnimation {
            target: icon
            property: "opacity"
            to: flight.fades ? 0 : 1
            duration: Theme.motion.fast
        }
    }

    InputRegion {
        window: root
        active: false
    }
}
