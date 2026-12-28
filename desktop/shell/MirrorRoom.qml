// On a screen that shows the same picture as the main one: nothing to see,
// only the status bar's room, reserved here too. The compositor may count a
// window as this screen's, and would make it as tall as the screen, under
// the status bar.
import QtQuick
import MFruit.Shell

ShellWindow {
    id: root

    scope: "mfruit-shell-mirror"
    title: "mfruit-shell mirror"
    layer: ShellWindow.BottomLayer
    edges: ShellWindow.TopEdge | ShellWindow.LeftEdge | ShellWindow.RightEdge
    exclusiveZone: height
    width: Screen.width

    InputRegion {
        window: root
        active: false
    }
}
