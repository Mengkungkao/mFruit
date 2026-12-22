// A window of the shell on one screen, as a layer-shell surface: on the
// background layer, over the whole screen, taking no keyboard focus. Being
// a layer surface keeps it under every app and out of Alt+Tab, where a
// normal window would end up.
//
// The layer-shell settings are attached properties of LayerShellQt's QML
// module (org.kde.layershell). Debian's copy describes none of its types to
// qmllint, so this file alone is linted without the checks for unknown types
// and properties.
import QtQuick
import org.kde.layershell as LayerShell
import MFruit

Window {
    // A name for the surface, so the compositor and tests can tell them apart.
    property string scope: "mfruit-shell"

    color: Theme.color.background

    LayerShell.Window.scope: scope
    LayerShell.Window.layer: LayerShell.Window.LayerBackground
    LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom
                               | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
    LayerShell.Window.exclusionZone: -1
    LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone
}
