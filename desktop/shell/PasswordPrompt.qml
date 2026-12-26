// The password prompt on its own surface, on the overlay layer over every
// app, taking the keyboard while it shows: an app has asked polkit for
// something that needs an administrator's password (PasswordAgent). The box
// (PasswordPanel) comes up in the middle of the dimmed screen, and goes when
// the password is right, with Cancel or Escape, or when the app that asked
// has gone. A tap beside it does nothing.
//
// Its exclusive zone is 0: the compositor keeps it clear of the status bar,
// and of the on-screen keyboard while that shows. So the box is always in
// the middle of what is left, and the bar's keyboard button is in reach.
import QtQuick
import MFruit
import MFruit.Shell

ShellWindow {
    id: root

    // Whether there is a screen to show on (Main.qml): with none, the
    // question waits.
    property bool hasScreen: true
    readonly property int request: PasswordAgent.request

    scope: "mfruit-shell-password"
    title: "mfruit-shell password"
    layer: ShellWindow.OverlayLayer
    edges: ShellWindow.TopEdge | ShellWindow.BottomEdge | ShellWindow.LeftEdge | ShellWindow.RightEdge
    exclusiveZone: 0
    keyboard: ShellWindow.ExclusiveKeyboard
    visible: hasScreen && PasswordAgent.asking

    onVisibleChanged: {
        console.debug(log, "password: prompt " + (visible ? "open" : "closed"));
        if (visible)
            appear();
    }
    // The next one that waited: afresh.
    onRequestChanged: {
        if (request !== 0 && visible)
            appear();
    }

    function appear() {
        panel.reset();
        panel.scale = Theme.reduceMotion ? 1 : 1.12;
        pop.restart();
    }

    LoggingCategory {
        id: log

        name: "mfruit.shell.password"
        defaultLogLevel: LoggingCategory.Info
    }

    Connections {
        target: PasswordAgent

        function onWrong() {
            console.debug(log, "password: wrong, asking again");
            panel.shake();
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.color.scrim

        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            onWheel: wheel => wheel.accepted = true
        }
    }

    PasswordPanel {
        id: panel

        readonly property string place: Math.round(x) + "," + Math.round(y) + " " + Math.round(width) + "x"
                                        + Math.round(height) + " in " + root.width + "x" + root.height

        x: Math.round((root.width - width) / 2)
        // With too little room even so, its foot shows: the field and the
        // buttons.
        y: Math.min(Math.round((root.height - height) / 2), root.height - height - Theme.space.xs)
        width: Math.min(implicitWidth, root.width - 2 * Theme.space.md)
        room: root.height - 2 * Theme.space.xs
        focus: true
        message: PasswordAgent.message
        people: PasswordAgent.people
        person: PasswordAgent.person
        question: PasswordAgent.question
        answerVisible: PasswordAgent.answerVisible
        checking: PasswordAgent.checking
        problem: PasswordAgent.problem

        onAnswered: text => PasswordAgent.answer(text)
        onCancelled: PasswordAgent.cancel()
        onPersonChosen: index => PasswordAgent.choose(index)
        // For the tests: where it is.
        onPlaceChanged: {
            if (root.visible)
                console.debug(log, "password: box at " + place);
        }
    }

    Spring {
        id: pop

        target: panel
        property: "scale"
        to: 1
        preset: Theme.motion.snappy
        epsilon: 0.001
    }
}
