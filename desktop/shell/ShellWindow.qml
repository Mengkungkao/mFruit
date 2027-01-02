// A window of the shell on one screen, as a layer-shell surface: the
// compositor keeps it in its layer, out of the window stack and out of
// Alt+Tab, where a normal window would end up. The background (and the home
// screen on it) and the dock sit on the bottom layer under every app, the
// dock over the background; the status bar and the dock in front sit on the
// top layer, over every app but full-screen ones;
// search sits on the overlay layer, over everything. Search and the other
// panels take the keyboard while they show, and an open folder does; the
// background, the bar and the dock never do.
//
// The layer-shell settings are attached properties of LayerShellQt's QML
// module (org.kde.layershell). Debian's copy describes none of its types to
// qmllint, so this file alone is linted without the checks for unknown types
// and properties; the other windows set the plain properties below.
import QtQuick
import org.kde.layershell as LayerShell

Window {
    // The same values as the protocol's.
    enum Layer {
        BackgroundLayer = 0,
        BottomLayer = 1,
        TopLayer = 2,
        OverlayLayer = 3
    }
    enum Edge {
        TopEdge = 1,
        BottomEdge = 2,
        LeftEdge = 4,
        RightEdge = 8
    }
    enum Keyboard {
        NoKeyboard = 0,
        ExclusiveKeyboard = 1,
        OnDemandKeyboard = 2
    }

    // A name for the surface, so the compositor and tests can tell them apart.
    property string scope: "mfruit-shell"
    property int layer: 0
    // The edges it is anchored to: TopEdge | LeftEdge | RightEdge is a bar
    // along the top, as wide as the screen.
    property int edges: 15
    // How far from its edge apps are kept: maximised windows stop there.
    // -1 lets it lie under the other surfaces.
    property int exclusiveZone: -1
    // Whether it takes the keyboard: never, always while it shows (over
    // everything else), or when clicked.
    property int keyboard: ShellWindow.NoKeyboard

    color: "transparent"

    LayerShell.Window.scope: scope
    LayerShell.Window.layer: layer
    LayerShell.Window.anchors: edges
    LayerShell.Window.exclusionZone: exclusiveZone
    LayerShell.Window.keyboardInteractivity: keyboard
}
