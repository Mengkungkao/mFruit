// The dock at the bottom of one screen, on the desktop: the shelf of apps
// (DockShelf), a little above the screen's edge, on the bottom layer, over
// the wallpaper and under the apps' windows. It shows where they leave it
// room, and reserves none: maximised apps reach the bottom of the screen,
// over it. Settings' Desktop & Dock page can have it reserve its room
// (Always Visible), or be away here too (Hidden). The home screen keeps its icons clear of it. It rises
// into place as the desktop fades in, when the shell starts (Entrance).
//
// Over the windows, DockFront brings the same shelf forward when the
// pointer comes to the edge, or onto this dock where windows leave it.
//
// The window is as wide as the screen and as tall as the shelf, the room
// above it and the gap under it, so the icons can grow and their names show
// without the surface changing size. Only the shelf, and the grown icons
// while the pointer is on them, take the pointer (InputRegion); the rest
// lets taps through to the desktop under it.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Effects
import MFruit
import MFruit.Shell
import "sizes.js" as Sizes

ShellWindow {
    id: root

    // How the dock comes in, whether its first frame is on the screen, and
    // whether its icons have their pictures.
    required property Entrance entrance
    readonly property alias drawn: firstFrame.done
    readonly property bool loaded: shelf.loaded && blurred.settled

    readonly property int screenWidth: Screen.width
    readonly property int screenHeight: Screen.height
    // What was chosen on Settings' Desktop & Dock page (DeskChoices): times
    // the size for the screen, how large an icon grows, and where the dock is
    // with windows open, "behind", "visible" or "hidden".
    property real iconScale: 1
    property alias magnification: shelf.magnification
    property string withWindows: "behind"
    // Always visible, it keeps the windows off its room, but not while the
    // on-screen keyboard shows: a small screen has none to spare.
    readonly property bool reserves: withWindows === "visible" && !Keyboard.visible

    // At first icons are as big as on the home screen (sizes.js): 56 pixels on
    // a 1080-line screen. The shelf is a little more, about a fourteenth of
    // the screen. With more apps than fit across nine tenths of the screen,
    // they get smaller, down to 20.
    readonly property int screenIconSize: Math.round(Sizes.appIcon(screenWidth, screenHeight) * iconScale)
    readonly property int iconSize: Math.max(20, Math.min(screenIconSize,
                                                          Math.floor(screenWidth * 0.9 / (DockApps.count * 1.1 + 0.4))))
    // The shelf floats this far above the screen's bottom edge.
    readonly property int gap: Theme.space.xs
    // The whole dock, from the screen's bottom edge: what the home screen
    // keeps clear of.
    readonly property int dockHeight: shelf.shelfHeight + gap
    // For DockFront: the pointer on this dock, and a finger.
    readonly property bool pointerOn: shelf.pointerOn

    // Its menu is open: the dock in front stays meanwhile.
    property bool menuOpen: false
    // An app from the home screen is over it; where that is, on the screen.
    property alias dropTarget: shelf.dropTarget
    property alias dropKey: shelf.dropKey
    property point dropPoint: Qt.point(0, 0)
    // What shows of the windows on this screen, whatever the others have.
    readonly property int showing: Windows.revision >= 0 ? Windows.showingOn(Screen.name) : Windows.NoWindow
    // The dock in front has come all the way, where this one is.
    property bool inFront: false
    // The home screen is being arranged: its apps and the dock's are dragged.
    property alias arranging: shelf.arranging
    // Carries an app that is dragged from here.
    property DockDrag drag: null
    // Where an app from the home screen would be added, on the screen.
    readonly property rect area: Qt.rect(shelf.screenPosition.x + shelf.dropRect.x, shelf.screenPosition.y + shelf.dropRect.y,
                                         shelf.dropRect.width, shelf.dropRect.height)

    signal touched
    // An app's menu, over its icon on the screen.
    signal menuRequested(string key, rect anchor, bool touch)

    // The app from the home screen over it is let go: into the room for it.
    function accept(desktopId: string) {
        shelf.accept(desktopId);
    }

    scope: "mfruit-shell-dock"
    title: "mfruit-shell dock"
    layer: ShellWindow.BottomLayer
    edges: ShellWindow.BottomEdge
    exclusiveZone: reserves ? dockHeight : 0
    width: screenWidth
    height: shelf.implicitHeight

    FirstFrame {
        id: firstFrame

        window: root
    }

    // The wallpaper, blurred once, under the material.
    ShellBackdrop {
        id: blurred
    }

    DockShelf {
        id: shelf

        y: (1 - root.entrance.place) * hiddenOffset
        // It comes out of black as the rest does (Entrance), but black over
        // it would show as a line along its round, soft edge: its own
        // colours are darkened instead, for as long as that takes.
        layer.enabled: !root.entrance.done
        layer.effect: MultiEffect {
            autoPaddingEnabled: false
            colorizationColor: "black"
            colorization: root.entrance.cover
        }
        width: parent.width
        height: implicitHeight
        model: DockApps
        away: root.withWindows === "hidden"
        solid: root.showing !== Windows.NoWindow
        replaced: root.inFront && !dropTarget && dragKey === ""
        iconSize: root.iconSize
        bottomGap: root.gap
        backdrop: blurred.texture
        dropX: root.dropPoint.x - screenPosition.x - width / 2
        // Where it is on the screen: in the middle, at the bottom.
        screenPosition: Qt.point((root.screenWidth - root.width) / 2, root.screenHeight - root.height + y)

        onActivated: index => DockApps.activate(index)
        onDragStarted: root.drag?.begin(shelf)
        onDragMoved: root.drag?.follow()
        onPlaced: (key, position) => DockApps.place(key, position)
        onTakenOut: key => root.drag?.takeOut(key)
        onLetDown: key => root.drag?.land(key)
        onTouched: root.touched()
        onMenuRequested: (key, anchor, touch) => root.menuRequested(key, Qt.rect(screenPosition.x + anchor.x,
                                                                               screenPosition.y + anchor.y,
                                                                               anchor.width, anchor.height), touch)
    }

    InputRegion {
        window: root
        rect: shelf.inputRect
        active: shelf.shown
    }

    function sayHeight() {
        console.info("mfruit-shell: dock on " + Screen.name + ", " + dockHeight + " pixels tall");
    }

    onDockHeightChanged: {
        if (entrance.done)
            sayHeight();
    }
    Component.onCompleted: sayHeight()
}
