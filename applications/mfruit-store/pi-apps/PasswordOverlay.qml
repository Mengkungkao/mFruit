// The password box over everything, as the desktop's own is: a layer-shell
// surface on the overlay layer, as large as the screen, that has the keyboard
// while it shows. Its exclusive zone is 0, so that the compositor keeps it
// clear of the status bar and of the on-screen keyboard.
//
// Debian's copy of org.kde.layershell describes none of its types to qmllint:
// this file alone is linted without the checks for those.
import QtQuick
import org.kde.layershell as LayerShell

Window {
    id: window

    required property var request

    title: "Administrator Password"
    color: "transparent"
    onClosing: view.cancel()

    LayerShell.Window.scope: "mfruit-store-password"
    // Overlay, every edge, exclusive: the protocol's values, as in the shell's
    // ShellWindow.
    LayerShell.Window.layer: 3
    LayerShell.Window.anchors: 15
    LayerShell.Window.exclusionZone: 0
    LayerShell.Window.keyboardInteractivity: 1

    PasswordView {
        id: view
        objectName: "view"

        anchors.fill: parent
        focus: true
        request: window.request
    }
}
