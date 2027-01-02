// The saved passwords are locked and a program wants them: the screen under
// the status bar blurs, with the dots for the passcode or a field for the
// password (KeyringPanel). It is on
// the overlay layer over every app and takes the keyboard while it shows. Once
// the password is right it fades, and the app is there under it; it also goes
// with Cancel or Escape, or when the program that asked has gone.
//
// Its exclusive zone is 0: the compositor keeps it clear of the status bar,
// and of the on-screen keyboard while that shows. So the field is always in
// what is left, and the bar's keyboard button is in reach.
import QtQuick
import MFruit
import MFruit.Shell

ShellWindow {
    id: root

    // Whether there is a screen to show on (Main.qml): with none, the
    // question waits. It waits for the administrator's password, too.
    property bool hasScreen: true
    readonly property bool open: hasScreen && KeyringAgent.asking && !PasswordAgent.asking

    scope: "mfruit-shell-keyring"
    title: "mfruit-shell keyring"
    layer: ShellWindow.OverlayLayer
    edges: ShellWindow.TopEdge | ShellWindow.BottomEdge | ShellWindow.LeftEdge | ShellWindow.RightEdge
    exclusiveZone: 0
    // The app has it again as soon as the fading starts.
    keyboard: open ? ShellWindow.ExclusiveKeyboard : ShellWindow.NoKeyboard
    visible: open || content.opacity > 0

    onOpenChanged: {
        console.debug(log, "keyring: screen " + (open ? "open" : "closed"));
        if (open) {
            waits.look();
            take();
            panel.prefersPassword = false;
            panel.reset();
        }
    }

    // Nothing that was typed stays.
    onVisibleChanged: {
        if (!visible)
            panel.reset();
    }

    // What is asked now. Not bound: once it is answered the agent has nothing
    // to show, and this is still to fade.
    function take() {
        panel.title = KeyringAgent.title;
        panel.message = KeyringAgent.message;
        panel.isNew = KeyringAgent.kind === KeyringAgent.NewPassword;
        panel.confirms = KeyringAgent.kind === KeyringAgent.Confirmation;
        panel.choice = KeyringAgent.choice;
        panel.ticked = KeyringAgent.choiceChosen;
        panel.continueText = KeyringAgent.continueText;
        panel.cancelText = KeyringAgent.cancelText;
        panel.takesPasscode = KeyringAgent.takesPasscode;
        panel.checking = KeyringAgent.checking;
        panel.problem = KeyringAgent.problem;
    }

    LoggingCategory {
        id: log

        name: "mfruit.shell.keyring"
        defaultLogLevel: LoggingCategory.Info
    }

    Connections {
        target: KeyringAgent

        function onChanged() {
            if (!root.open)
                return;
            const other = panel.isNew !== (KeyringAgent.kind === KeyringAgent.NewPassword)
                        || panel.confirms !== (KeyringAgent.kind === KeyringAgent.Confirmation);
            const was = panel.checking;
            root.take();
            // The next question, such as a new password after the old one.
            if (other || (was && !panel.checking))
                panel.reset();
        }
        function onWrong() {
            console.debug(log, "keyring: wrong, asking again");
            waits.look();
            panel.shake();
        }
    }

    // After too many wrong passcodes.
    TryWait {
        id: waits
    }

    // The wallpaper, blurred, under the material.
    ShellBackdrop {
        id: blurred

        active: root.visible
    }

    Item {
        id: content

        anchors.fill: parent
        opacity: root.open ? 1 : 0

        Behavior on opacity {
            NumberAnimation {
                // A fade keeps its time with reduced motion.
                duration: Math.max(Theme.motion.fade, root.open ? Theme.motion.medium : Theme.motion.slow)
                easing.type: Theme.motion.easeOut
            }
        }

        MaterialRect {
            anchors.fill: parent
            radius: 0
            material: Theme.material.thick
            backdrop: blurred.texture
            backdropOffset: Qt.point(0, root.Screen.height - root.height)
        }
        // Nothing under it is to be pressed while it shows.
        MouseArea {
            anchors.fill: parent
            enabled: root.open
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            onWheel: wheel => wheel.accepted = true
        }

        KeyringPanel {
            id: panel

            anchors.fill: parent
            enabled: root.open
            focus: true
            scale: root.open || Theme.reduceMotion ? 1 : 1.04
            padShown: Keyboard.passcodeButtons
            waits: waits.passcode
            waitTakes: waits.passcodeTakes
            onAnswered: (text, ticked, passcode) => KeyringAgent.answer(text, ticked, passcode)
            onCancelled: KeyringAgent.cancel()

            Behavior on scale {
                NumberAnimation {
                    duration: Theme.motion.slow
                    easing.type: Theme.motion.easeOut
                }
            }
        }
    }
}
