// Asks for the password: the desktop's own box for it (PasswordPanel, the
// shell's), in the middle of the dimmed screen. PasswordOverlay puts it over
// every window, and PasswordPlain in a window where there is no labwc.
import QtQuick
import MFruit

FocusScope {
    id: view

    // Of PasswordWindow: app, installing, wrong (the last password was),
    // person { name, realName, initials }, dark, accent.
    required property var request
    property bool answering: false
    property bool ready: false

    signal answered(string password)
    signal cancelled

    function cancel() {
        if (!answering)
            cancelled();
    }

    // For the tests: where the box is. Not before the category has its name.
    function logPlace() {
        if (ready)
            console.debug(log, "password: box at " + panel.place);
    }

    implicitWidth: panel.implicitWidth + 2 * Theme.space.lg
    implicitHeight: panel.implicitHeight + 2 * Theme.space.lg

    Component.onCompleted: {
        panel.reset();
        if (request.wrong)
            panel.shake();
        ready = true;
        logPlace();
    }

    LoggingCategory {
        id: log

        name: "mfruit.store.password"
        defaultLogLevel: LoggingCategory.Info
    }

    // The desktop's light or dark and its accent.
    Binding {
        target: Theme
        property: "colorScheme"
        value: view.request.dark ? Qt.ColorScheme.Dark : Qt.ColorScheme.Light
        when: view.request.accent !== ""
    }
    Binding {
        target: Theme
        property: "accent"
        value: view.request.accent
        when: view.request.accent !== ""
    }

    // A tap beside the box does nothing.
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
        objectName: "panel"

        readonly property string place: Math.round(x) + "," + Math.round(y) + " " + Math.round(width) + "x"
                                        + Math.round(height) + " in " + view.width + "x" + view.height

        x: Math.round((view.width - width) / 2)
        // With too little room even so, its foot shows: the field and the
        // buttons.
        y: Math.min(Math.round((view.height - height) / 2), view.height - height - Theme.space.xs)
        width: Math.min(implicitWidth, view.width - 2 * Theme.space.md)
        room: view.height - 2 * Theme.space.xs
        focus: true
        people: [view.request.person]
        message: "The Pi-Apps script that " + (view.request.installing ? "installs " : "removes ") + view.request.app
                 + " asks for full control of this computer."
        problem: view.request.wrong ? "That password was not right. Try again." : ""
        onAnswered: text => {
            view.answering = true;
            view.answered(text);
        }
        onCancelled: view.cancel()
        onPlaceChanged: view.logPlace()
    }
}
