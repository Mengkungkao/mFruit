// The password box in a window like any other, as large as the box: where
// PasswordOverlay cannot be, in another desktop or off screen.
import QtQuick

Window {
    id: window

    required property var request

    title: "Administrator Password"
    width: view.implicitWidth
    height: view.implicitHeight
    onClosing: view.cancel()

    PasswordView {
        id: view
        objectName: "view"

        anchors.fill: parent
        focus: true
        request: window.request
    }
}
