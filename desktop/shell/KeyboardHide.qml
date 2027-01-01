// The button that puts the on-screen keyboard away: a tab standing on the
// keyboard at the right, over the app. squeekboard has no such key. It shows
// while the keyboard does, and never takes the keyboard's place in the app:
// the text field keeps the focus.
import QtQuick
import MFruit
import MFruit.Shell

ShellWindow {
    id: root

    // Whether there is a screen to show on (Main.qml).
    property bool hasScreen: true

    scope: "mfruit-shell-keyboard-hide"
    title: "mfruit-shell hide keyboard"
    layer: ShellWindow.TopLayer
    edges: ShellWindow.BottomEdge | ShellWindow.RightEdge
    // 0: kept clear of the keyboard's zone, so on top of it, wherever that is.
    exclusiveZone: 0
    keyboard: ShellWindow.NoKeyboard
    width: button.implicitWidth + Theme.space.xs
    height: button.implicitHeight
    visible: hasScreen && Keyboard.visible

    KeyboardHideButton {
        id: button

        onClicked: {
            // One press, once: it may have gone by itself meanwhile.
            if (Keyboard.visible)
                Keyboard.toggle();
        }
    }
}
