// After another arrangement of the screens was chosen in Control Centre
// (Displays.arrange): whether to keep it. It is on its own surface over
// everything, on the main screen as it is now, and takes the keyboard. With
// no answer the screens go back by themselves: whoever cannot see the
// question only has to wait.
import QtQuick
import MFruit
import MFruit.Shell

ShellWindow {
    id: root

    // Whether there is a screen to show on (Main.qml).
    property bool hasScreen: true
    readonly property int seconds: Displays.secondsLeft
    // The screen it is on.
    property string shownOn: ""

    scope: "mfruit-shell-screens"
    title: "mfruit-shell screens"
    layer: ShellWindow.OverlayLayer
    edges: ShellWindow.TopEdge | ShellWindow.BottomEdge | ShellWindow.LeftEdge | ShellWindow.RightEdge
    exclusiveZone: -1
    keyboard: ShellWindow.ExclusiveKeyboard
    visible: false

    onVisibleChanged: console.debug(log, "displays: question " + (visible ? "open on " + shownOn : "closed"))
    onHasScreenChanged: {
        if (!hasScreen)
            visible = false;
    }

    // Shows the question on the screen that is the main one now, by its
    // name. Main.qml calls it when the screens have settled: the one it would
    // have been on, or was on, may have just been turned off, and a surface
    // stays with its screen.
    function follow(name: string) {
        if (!hasScreen || !Displays.asking)
            return;
        if (visible && shownOn !== name)
            visible = false;
        shownOn = name;
        visible = true;
    }

    LoggingCategory {
        id: log

        name: "mfruit.shell.displays"
        defaultLogLevel: LoggingCategory.Info
    }

    Connections {
        target: Displays

        function onAskingChanged() {
            if (Displays.asking) {
                question.open();
                Displays.settle();
            } else {
                question.close();
            }
        }
        function onFailed(message: string) {
            Notifications.notify(qsTr("Screens"), 0, "", qsTr("The screens didn’t change"), message, [], {}, -1);
        }
    }

    Alert {
        id: question
        objectName: "question"

        // Enter means Keep only once a second has gone by: the Enter that
        // chose the arrangement may still be held down.
        readonly property bool armed: root.seconds < Displays.secondsToAnswer

        title: qsTr("Keep This Arrangement?")
        message: root.seconds === 1 ? qsTr("The screens go back to how they were in 1 second.")
                 : qsTr("The screens go back to how they were in %1 seconds.").arg(root.seconds)
        buttons: [{ text: qsTr("Go Back"), role: "cancel" }, { text: qsTr("Keep"), role: armed ? "default" : "" }]
        // It has faded out.
        onVisibleChanged: {
            if (!visible)
                root.visible = false;
        }
        onClicked: index => {
            if (index === 1)
                Displays.keep();
            else
                Displays.goBack();
        }
    }
}
