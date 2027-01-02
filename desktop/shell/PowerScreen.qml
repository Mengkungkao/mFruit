// Holding the computer's button for three seconds dims every screen and shows
// Log Out, Restart and Shut Down on it, nothing else (PowerChoices). Each asks
// first, on the screen it was pressed on. Main.qml makes one for each screen,
// and all of them open and close together. Cancelling the question, a tap
// beside the buttons and the computer's button take it all away.
import QtQuick
import MFruit.Shell

ShellWindow {
    id: root

    // They show, on all the screens.
    property bool open: false
    // The screen with the question, or "".
    property string asking: ""
    property string name: ""
    // The keyboard is on this one until another has the question.
    property bool main: false

    signal asked(string on)
    signal finished

    scope: "mfruit-shell-power"
    title: "mfruit-shell Power"
    layer: ShellWindow.OverlayLayer
    edges: ShellWindow.TopEdge | ShellWindow.BottomEdge | ShellWindow.LeftEdge | ShellWindow.RightEdge
    exclusiveZone: -1
    keyboard: open && (asking === "" ? main : asking === name) ? ShellWindow.ExclusiveKeyboard : ShellWindow.NoKeyboard
    visible: open || !choices.settled || question.visible

    onOpenChanged: {
        if (open)
            choices.focusFirst();
        else
            question.close();
    }

    function ask(action: string) {
        root.asked(root.name);
        question.ask(action);
    }

    PowerChoices {
        id: choices

        anchors.fill: parent
        shown: root.open
        canLogOut: SessionControl.canLogOut
        canReboot: SessionControl.canReboot
        canPowerOff: SessionControl.canPowerOff
        onLogOutRequested: root.ask("logOut")
        onRestartRequested: root.ask("restart")
        onShutDownRequested: root.ask("shutDown")
        onCancelled: root.finished()
    }
    PowerQuestion {
        id: question

        onClicked: root.finished()
        onAgreed: action => SessionControl.act(action)
    }
}
