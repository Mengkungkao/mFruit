// What a locked desktop shows. First the person's wallpaper with the date and
// the time; a swipe up, a press or any key brings what opens it: the passcode
// (PasscodePane) for who has one, or the password. Left alone it goes back to
// the time. Nothing of the desktop shows, and there is no Restart or Shut
// Down, which would lose what is open.
//
// On a touch screen, or with no keyboard, it is laid out as on a tablet: the
// time gives way to the dots and the number buttons in the middle. At a
// monitor with a keyboard it is as on a desktop computer: the time stays, and
// the person's picture, name and a field are near the bottom.
//
// The passcode and the password turn into each other (mix): the dots draw
// apart into the field while the number buttons fade. Everything follows mix
// and reveal, so a change of mind halfway goes on from there. Under Reduce
// Motion both only fade.
//
// A wrong password shakes the field, or under Reduce Motion only shows the
// message. The on-screen keyboard comes up with the field when no keyboard is
// connected, or always when the person chose so on Settings' Accessibility
// page, and with the button at the bottom left. What can be typed into, and
// the keyboard, are the login screen's (desktop/common/qml/login).
//
// After four wrong ones in a row the next has to wait (TryWait, WaitPane): the
// passcode and the password each for themselves, so that one can be used while
// the other waits.
import QtQuick
import QtQuick.Templates as T
import MFruit

FocusScope {
    id: screen

    required property PasswordCheck check
    required property string realName
    required property string initials
    property url wallpaper

    readonly property bool busy: check.checking || check.done
    property string errorText: ""
    // The person asked for the password, or has to type it.
    property bool usingPassword: false
    // What is being checked is a passcode.
    property bool passcodeEntered: false
    readonly property bool passcode: check.passcode && !usingPassword
    // What would be typed has to wait.
    readonly property alias waits: tryWait
    readonly property bool held: (passcode ? tryWait.passcode : tryWait.password) > 0

    // Woken: there is something to type into. reveal is how far that is there.
    property bool entering: false
    property real reveal: 0
    // How long it waits for the next key or press before the time is back.
    property int patience: 30000
    // From the passcode, 0, to the password, 1.
    property real mix: passcode ? 0 : 1
    // It is right: everything leaves, and the wallpaper is the desktop's.
    property real leave: check.done ? 1 : 0

    // Number buttons, and the layout of a tablet.
    readonly property bool padShown: keyboards.touchScreen || !keyboards.connected || access.keyboardAlways
    readonly property bool still: Theme.reduceMotion

    property bool keyboardShown: false
    // How far it is up, 0 to 1; under Reduce Motion it fades in its place.
    property real keyboardUp: keyboardShown ? 1 : 0
    readonly property real roomAboveKeyboard: height - keyboard.height

    // Where the middle of the dots is, and of the field: one place as they
    // turn into each other.
    readonly property real titleRoom: padShown && height >= 400 ? title.height + Theme.space.md : 0
    readonly property real passcodeLine: padShown
        ? (height - titleRoom - pane.height) / 2 + titleRoom + pane.dotsHeight / 2
        : lowLine
    // The way back to the passcode stays above the keyboard when it fits.
    readonly property bool roomForLink: roomAboveKeyboard >= 220
    readonly property real passwordLine: {
        const resting = padShown ? height * 0.4 : lowLine;
        const raised = Math.max(field.height / 2 + Theme.space.xs,
                                Math.min(resting, roomAboveKeyboard - field.height / 2 - message.height - Theme.space.xl
                                         - (check.passcode && roomForLink ? Theme.space.touchTarget : 0)));
        return resting + (raised - resting) * keyboardUp;
    }
    // Near the bottom, with the message and the line to press under it.
    readonly property real lowLine: height - Math.max(Theme.space.xs, height * 0.05) - Theme.space.touchTarget
                                    - Theme.space.lg - Theme.space.md - field.height / 2
    readonly property real place: still ? (passcode ? 0 : 1) : mix
    readonly property real line: passcodeLine + (passwordLine - passcodeLine) * place
    // What comes up from below, and leaves at the top.
    readonly property real drift: still ? 0 : (1 - reveal) * height * 0.12 - leave * height * 0.15

    Behavior on mix {
        NumberAnimation { duration: screen.still ? Theme.motion.fade : Theme.motion.medium; easing.type: Theme.motion.easeInOut }
    }
    Behavior on leave {
        NumberAnimation { duration: Theme.motion.fade; easing.type: Theme.motion.easeInOut }
    }
    Behavior on keyboardUp {
        NumberAnimation { duration: Theme.motion.medium > 0 ? Theme.motion.medium : Theme.motion.fade; easing.type: Theme.motion.easeInOut }
    }
    NumberAnimation {
        id: revealing

        target: screen
        property: "reveal"
        duration: screen.still ? Theme.motion.fade : Theme.motion.medium
        easing.type: Theme.motion.easeOut
    }

    // To what is typed, from wherever a finger has left it.
    function wake() {
        if (!entering) {
            tryWait.look();
            entering = true;
            keyboardShown = !passcode && !held && wantsKeyboard();
            typeHere();
        }
        settle();
    }

    // Back to the time.
    function rest() {
        entering = false;
        keyboardShown = false;
        usingPassword = false;
        empty();
        atRest.forceActiveFocus();
        settle();
    }

    function settle() {
        revealing.to = entering ? 1 : 0;
        revealing.restart();
    }

    function empty() {
        errorText = "";
        pane.errorText = "";
        pane.clear();
        field.clear();
    }

    function wantsKeyboard(): bool {
        return !keyboards.connected || access.keyboardAlways;
    }

    function submit() {
        if (busy || held)
            return;
        passcodeEntered = false;
        check.check(field);
    }

    function submitPasscode() {
        passcodeEntered = true;
        check.checkPasscode(pane);
    }

    // Where the keys go.
    function typeHere() {
        if (!entering)
            atRest.forceActiveFocus();
        else if (held)
            waitPane.forceActiveFocus();
        else if (passcode)
            pane.forceActiveFocus();
        else
            field.forceActiveFocus();
    }

    function usePassword(password: bool) {
        usingPassword = password;
        empty();
        // In the same movement: no second press for it.
        keyboardShown = password && !held && wantsKeyboard();
        typeHere();
    }

    onHeldChanged: {
        if (!entering)
            return;
        empty();
        keyboardShown = !held && !passcode && wantsKeyboard();
        typeHere();
    }

    // The first one clears what is there, the next goes back to the time.
    Keys.onEscapePressed: {
        if (busy)
            return;
        if (errorText !== "" || field.text !== "")
            empty();
        else
            rest();
    }

    Component.onCompleted: atRest.forceActiveFocus()

    Connections {
        target: screen.check

        function onRejected(wrong) {
            tryWait.look();
            // It says so itself.
            if (screen.held)
                return;
            if (screen.passcodeEntered) {
                if (wrong && screen.check.passcode) {
                    pane.errorText = qsTr("Wrong passcode. Try again.");
                    pane.shake();
                    pane.forceActiveFocus();
                    return;
                }
                screen.usePassword(true);
                screen.errorText = wrong ? qsTr("Too many wrong passcodes. Enter your password.")
                                         : qsTr("The passcode could not be checked. Enter your password.");
                return;
            }
            screen.errorText = wrong ? qsTr("Incorrect password. Try again.")
                                     : qsTr("The password could not be checked. Try again.");
            if (wrong && !Theme.reduceMotion)
                shake.restart();
            field.forceActiveFocus();
        }
    }

    TryWait {
        id: tryWait
    }

    AccessChoices {
        id: access
    }

    Keyboards {
        id: keyboards

        onConnectedChanged: {
            if (connected && !access.keyboardAlways)
                screen.keyboardShown = false;
        }
    }

    // Started again by every sign of the person.
    Timer {
        id: waiting

        // What changes when they do something.
        readonly property string signs: [pane.text, field.text, field.cursorPosition, pane.errorText, screen.errorText,
                                         screen.keyboardShown, screen.usingPassword, keyboard.page, keyboard.shift].join("|")

        interval: screen.patience
        running: screen.entering && !screen.busy && !swipe.active
        onSignsChanged: {
            if (running)
                restart();
        }
        onTriggered: screen.rest()
    }

    // Has the keys while the time shows. The key that wakes it counts, when it
    // is part of what is typed.
    Item {
        id: atRest

        focus: true
        Keys.onPressed: event => {
            event.accepted = true;
            if (event.isAutoRepeat || screen.busy)
                return;
            screen.wake();
            if (screen.held)
                return;
            if (event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))
                return;
            if (event.text.length !== 1 || event.text <= " " || event.text === "\x7f")
                return;
            if (!screen.passcode)
                field.insert(0, event.text);
            else if (/^[0-9]$/.test(event.text))
                pane.enter(event.text);
        }
    }

    LockBackdrop {
        anchors.fill: parent
        picture: screen.wallpaper
        soft: screen.reveal * (1 - screen.leave)
    }

    TapHandler {
        enabled: !screen.entering
        onTapped: screen.wake()
    }

    // It follows the finger, and goes on or back from where that leaves it.
    DragHandler {
        id: swipe

        readonly property real way: Math.max(120, screen.height * 0.35)

        target: null
        xAxis.enabled: false
        enabled: !screen.entering || active
        onActiveChanged: {
            if (active) {
                revealing.stop();
            } else if (screen.reveal > 0.3 || centroid.velocity.y < -300) {
                screen.wake();
            } else {
                screen.settle();
            }
        }
        onActiveTranslationChanged: {
            if (active && !screen.entering)
                screen.reveal = Math.max(0, Math.min(1, -activeTranslation.y / way));
        }
    }

    ClockFace {
        id: clockFace

        readonly property bool fits: y + height + Theme.space.xs <= card.y

        objectName: "clock"
        x: Math.round((parent.width - width) / 2)
        y: Math.round(parent.height * 0.1 + (screen.padShown ? -0.08 * parent.height * (screen.still ? 0 : screen.reveal) : 0)
                      - (screen.still ? 0 : screen.leave * parent.height * 0.15))
        shortSide: Math.min(screen.width, screen.height)
        share: 0.17
        dateColor: Theme.color.label
        opacity: (1 - screen.leave) * (screen.padShown ? Math.max(0, 1 - 1.5 * screen.reveal) : fits ? 1 : 1 - screen.keyboardUp)
    }

    // Who it is, at a monitor.
    Column {
        id: card

        objectName: "card"
        x: Math.round((parent.width - width) / 2)
        y: Math.round(screen.line - field.height / 2 - Theme.space.md - height - (screen.still ? 0 : screen.leave * parent.height * 0.15))
        width: Math.min(300, parent.width - 2 * Theme.space.md)
        spacing: Theme.space.xs
        visible: !screen.padShown
        opacity: 1 - screen.leave

        Rectangle {
            objectName: "avatar"

            // It makes room for the time, and above the keyboard.
            readonly property real full: screen.height >= 480 ? 72 : 0

            anchors.horizontalCenter: parent.horizontalCenter
            width: full * (1 - (screen.roomAboveKeyboard >= 330 ? 0 : screen.keyboardUp))
            height: width
            visible: width > 0
            radius: width / 2
            gradient: Gradient {
                GradientStop { position: 0; color: Theme.color.orange }
                GradientStop { position: 1; color: Theme.color.accent }
            }

            Text {
                anchors.centerIn: parent
                font.family: "Inter Display"
                font.pixelSize: 28
                scale: parent.width / 72
                font.weight: Font.DemiBold
                color: "white"
                text: screen.initials
            }
        }

        Label {
            objectName: "userName"
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            textStyle: Theme.type.headline
            elide: Text.ElideRight
            text: screen.realName
        }
    }

    Label {
        objectName: "restHint"
        x: Math.round((parent.width - width) / 2)
        y: Math.round(screen.padShown ? parent.height - height - Theme.space.xl : screen.lowLine - height / 2)
        textStyle: Theme.type.callout
        opacity: Math.max(0, 1 - 2 * screen.reveal) * (1 - screen.leave)
        visible: opacity > 0
        text: screen.padShown ? qsTr("Swipe up to unlock") : qsTr("Press any key to unlock")
    }

    Item {
        id: entry

        objectName: "entry"
        width: parent.width
        height: parent.height
        y: Math.round(screen.drift)
        opacity: screen.reveal * (1 - screen.leave)
        // At once, or what is typed into could not take the keys.
        visible: screen.entering || opacity > 0

        Label {
            id: title

            objectName: "title"
            x: Math.round((parent.width - width) / 2)
            y: Math.round(screen.line - Theme.space.md - height
                          - (pane.dotsHeight + (field.height - pane.dotsHeight) * screen.place) / 2)
            visible: screen.padShown && y >= 0 && screen.height >= 400 && !screen.held
            textStyle: Theme.type.title3
            text: screen.passcode ? qsTr("Enter Passcode") : qsTr("Enter Password")
        }

        PasscodePane {
            id: pane

            objectName: "passcodePane"
            x: Math.round((parent.width - width) / 2)
            y: Math.round(screen.line - dotsHeight / 2)
            visible: screen.passcode || screen.mix < 1
            active: screen.entering && screen.passcode
            gone: screen.mix
            padShown: screen.padShown
            room: screen.height - screen.titleRoom - 2 * Theme.space.xs
            busy: screen.busy && screen.passcodeEntered
            fadedOut: screen.held
            onSubmitted: screen.submitPasscode()
            onUsePassword: screen.usePassword(true)
        }

        PasswordField {
            id: field

            property real shakeOffset: 0

            objectName: "passwordField"
            x: Math.round((parent.width - width) / 2 + shakeOffset)
            y: Math.round(screen.line - height / 2)
            width: Math.min(implicitWidth, screen.width - 2 * Theme.space.md)
            visible: !screen.passcode || screen.mix > 0
            active: screen.entering && !screen.passcode
            opening: screen.mix
            submitText: qsTr("Unlock")
            busy: screen.busy
            fadedOut: screen.held
            onPressed: {
                if (screen.wantsKeyboard())
                    screen.keyboardShown = true;
            }
            onTextEdited: screen.errorText = ""
            onSubmitted: screen.submit()
        }

        Label {
            id: message

            objectName: "message"
            x: Math.round((parent.width - width) / 2)
            y: field.y + field.height + Theme.space.xs
            width: Math.min(360, parent.width - 2 * Theme.space.md)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            textStyle: Theme.type.footnote
            color: Theme.color.danger
            text: screen.errorText
            visible: text !== "" && !screen.passcode && !screen.held
        }

        LinkButton {
            objectName: "usePasscode"
            x: Math.round((parent.width - width) / 2)
            y: field.y + field.height + Theme.space.xs + Theme.space.lg
            opacity: field.filled * (screen.roomForLink ? 1 : 1 - screen.keyboardUp)
            visible: screen.check.passcode && opacity > 0 && !screen.held
            enabled: screen.usingPassword && (screen.roomForLink || !screen.keyboardShown) && !screen.busy
            text: qsTr("Use Passcode")
            onClicked: screen.usePassword(false)
        }

        // In the middle as on a tablet, or where the field is.
        WaitPane {
            id: waitPane

            objectName: "waitPane"
            x: Math.round((parent.width - width) / 2)
            y: Math.round(screen.padShown ? (parent.height - height) / 2 : screen.line - field.height / 2)
            width: Math.min(implicitWidth, screen.width - 2 * Theme.space.md)
            room: screen.padShown ? screen.height : screen.height - y
            remaining: screen.passcode ? tryWait.passcode : tryWait.password
            takes: screen.passcode ? tryWait.passcodeTakes : tryWait.passwordTakes
            other: screen.passcode ? (tryWait.password > 0 ? "" : qsTr("Use Password"))
                                   : (!screen.check.passcode || tryWait.passcode > 0 ? "" : qsTr("Use Passcode"))
            onUseOther: screen.usePassword(screen.passcode)
        }
    }

    SequentialAnimation {
        id: shake

        NumberAnimation { target: field; property: "shakeOffset"; to: -12; duration: 50 }
        NumberAnimation { target: field; property: "shakeOffset"; to: 12; duration: 80 }
        NumberAnimation { target: field; property: "shakeOffset"; to: -8; duration: 70 }
        NumberAnimation { target: field; property: "shakeOffset"; to: 6; duration: 60 }
        NumberAnimation { target: field; property: "shakeOffset"; to: 0; duration: 50 }
    }

    T.AbstractButton {
        id: keyboardButton

        objectName: "keyboardButton"
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: Theme.space.xl
        width: Theme.space.touchTarget
        height: width
        // The field keeps the focus: there is nothing else to type into.
        focusPolicy: Qt.NoFocus
        enabled: screen.entering && !screen.passcode && !screen.held && !screen.busy
        opacity: screen.held ? 0 : entry.opacity * field.filled * (1 - screen.keyboardUp)
        visible: opacity > 0
        text: qsTr("Keyboard")
        Accessible.name: text
        onClicked: {
            field.forceActiveFocus();
            screen.keyboardShown = true;
        }

        contentItem: Item {
            Glyph {
                anchors.centerIn: parent
                name: "keyboard"
                color: keyboardButton.pressed ? Theme.color.secondaryLabel : Theme.color.label
            }
        }
        background: Rectangle {
            radius: height / 2
            color: keyboardButton.hovered ? Theme.color.tertiaryFill : "transparent"
        }
    }

    ScreenKeyboard {
        id: keyboard

        objectName: "keyboard"
        width: parent.width
        height: implicitHeight
        y: Math.round(parent.height - height * (Theme.reduceMotion ? 1 : screen.keyboardUp))
        opacity: (Theme.reduceMotion ? screen.keyboardUp : 1) * (1 - screen.leave)
        visible: screen.keyboardUp > 0
        enabled: screen.keyboardShown && !screen.busy
        shortSide: Math.min(screen.width, screen.height)
        target: field
        returnText: qsTr("Unlock")
        onTyped: screen.errorText = ""
        onReturned: screen.submit()
        onHideRequested: screen.keyboardShown = false
        onVisibleChanged: {
            if (!visible)
                reset();
        }
    }
}
