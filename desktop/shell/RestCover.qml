// The black over a screen as it fades to rest, while it is off, and for a
// moment after it is back: over everything, full-screen windows too. It takes
// the click and the key that wake the screen, so that neither does anything
// to what is under it, which nobody saw.
import QtQuick
import MFruit
import MFruit.Shell

ShellWindow {
    id: root

    // One of them takes the keyboard.
    property bool main: false

    scope: "mfruit-shell-rest"
    title: "mfruit-shell Rest"
    layer: ShellWindow.OverlayLayer
    edges: ShellWindow.TopEdge | ShellWindow.BottomEdge | ShellWindow.LeftEdge | ShellWindow.RightEdge
    exclusiveZone: -1
    keyboard: main && Rest.resting ? ShellWindow.ExclusiveKeyboard : ShellWindow.NoKeyboard
    visible: Rest.dark || black.opacity > 0

    Rectangle {
        id: black

        anchors.fill: parent
        color: "#000000"
        opacity: Rest.dark ? 1 : 0

        Behavior on opacity {
            NumberAnimation {
                duration: Rest.dark ? Rest.fadeTime : Theme.motion.medium
                easing.type: Easing.InOutQuad
            }
        }
    }
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        cursorShape: Qt.BlankCursor
        onWheel: wheel => wheel.accepted = true
    }
    Item {
        focus: true
        Keys.onPressed: event => event.accepted = true
    }
}
