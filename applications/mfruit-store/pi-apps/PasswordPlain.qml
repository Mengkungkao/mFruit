// The password box in a window like any other, with room for all of it: where
// PasswordOverlay cannot be, in another desktop or off screen.
import QtQuick

Window {
    id: window

    required property var request

    title: "Administrator Password"
    width: 420
    height: 440
    onClosing: view.cancel()

    PasswordView {
        id: view
        objectName: "view"

        anchors.fill: parent
        focus: true
        request: window.request
    }
}
