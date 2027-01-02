// The dock over the apps' windows, on one screen: the same shelf as the dock
// on the desktop (Dock.qml), in the same place, on the top layer. It shows
// only when brought forward, and its shelf, in the thick material with a
// shadow, stands off the apps (DockShelf, front).
//
// With windows showing, the dock on the desktop stays under them. The
// pointer at the screen's bottom edge under the dock, or on the dock where
// windows leave it, brings this one forward, where the dock is; it goes back
// a moment after the pointer leaves. With a maximised window showing, which
// covers the dock, the pointer at the edge brings it up from below the
// edge. A finger does the same and it stays a while. With no window showing
// it takes no input and stays back: the dock on the desktop is all there is.
//
// Settings' Desktop & Dock page can have it stay in front while windows show
// (Always Visible), or come up from below the edge every time, with no window
// showing too (Hidden).
//
// labwc tells the shell what windows show and on which screen, not where on it
// (the foreign-toplevel protocol has no geometry). Each screen's dock goes by
// its own windows: a maximised one on another screen leaves the home screen
// here, with its dock, as it is.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

ShellWindow {
    id: root

    // The dock on the desktop on this screen: its size, its apps, and the
    // pointer and fingers on it.
    required property Dock dock
    // It is where the one on the desktop is, which is not drawn meanwhile. Not
    // over a maximised window, which covers that one: wholly covered it gets
    // no frames, and would come back a moment late.
    readonly property bool replaces: shelf.inPlace && shelf.mode === DockShelf.Behind
    // Carries an app that is dragged from here.
    property DockDrag drag: null

    scope: "mfruit-shell-dock-front"
    title: "mfruit-shell dock front"
    layer: ShellWindow.TopLayer
    edges: ShellWindow.BottomEdge
    // In the dock's own room, when it reserves one.
    exclusiveZone: dock.reserves ? -1 : 0
    width: dock.width
    height: dock.height

    function showChange() {
        if (dock.entrance.done)
            shelf.reveal(2500);
    }

    // The wallpaper, blurred once, under the material: once a window has
    // shown, so the shell starts with one blur less.
    ShellBackdrop {
        id: blurred

        active: false
    }

    DockShelf {
        id: shelf

        width: parent.width
        height: implicitHeight
        front: true
        mode: root.dock.withWindows === "hidden" ? DockShelf.Hide
            : root.dock.showing === Windows.Maximised && !root.dock.reserves ? DockShelf.Hide
            : root.dock.showing !== Windows.NoWindow ? DockShelf.Behind : DockShelf.Rest
        // The one on the desktop makes room for an app from the home screen.
        always: root.dock.reserves && !root.dock.dropTarget
        // With no window there is nothing at the edge to tap by mistake.
        revealHeight: root.dock.showing === Windows.NoWindow ? 12 : 2
        magnification: root.dock.magnification
        held: root.dock.pointerOn || root.dock.menuOpen
        model: DockApps
        iconSize: root.dock.iconSize
        bottomGap: root.dock.gap
        backdrop: blurred.texture
        screenPosition: Qt.point((root.dock.screenWidth - root.width) / 2, root.dock.screenHeight - root.height)

        // Hidden, this is the only dock on the home screen too. Over windows
        // nothing is dragged, whether the home screen is still arranged or not.
        arranging: root.dock.arranging && root.dock.showing === Windows.NoWindow

        onActivated: index => DockApps.activate(index)
        onDragStarted: root.drag?.begin(shelf)
        onDragMoved: root.drag?.follow()
        onPlaced: (key, position) => DockApps.place(key, position)
        onTakenOut: key => root.drag?.takeOut(key)
        onLetDown: key => root.drag?.land(key)
        onMenuRequested: (key, anchor, touch) => root.dock.menuRequested(key, Qt.rect(screenPosition.x + anchor.x,
                                                                                    screenPosition.y + anchor.y,
                                                                                    anchor.width, anchor.height), touch)
        onModeChanged: {
            blurred.active = true;
            console.info("mfruit-shell: dock " + ["at rest", "behind the windows", "hidden"][mode] + " on " + Screen.name);
        }
        onShownChanged: console.info("mfruit-shell: dock " + (shown ? "brought forward" : "sent back") + " on " + Screen.name)
    }

    Connections {
        target: root.dock

        function onTouched() {
            shelf.reveal(shelf.touchHold);
        }
        // Settings changes how it looks: where the person can see it.
        function onIconScaleChanged() {
            root.showChange();
        }
        function onMagnificationChanged() {
            root.showChange();
        }
    }

    InputRegion {
        window: root
        rect: shelf.inputRect
        active: shelf.mode !== DockShelf.Rest
    }
}
