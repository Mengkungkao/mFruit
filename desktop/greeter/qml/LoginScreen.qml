// The mFruit OS login screen: the time and date, who logs in, their
// password, and Restart and Shut Down. It logs in through greetd (client)
// and emits sessionStarted when greetd has the user's session ready. Once the
// password is right, the clock, the field and the buttons fade, and an
// indicator turns where the field was, under the person's picture and name,
// for welcomeTime at least, so it is seen: greetd is ready within a moment.
// Then the whole screen fades to black and it emits done: the greeter quits
// and greetd starts the session, whose first picture comes up from black.
//
// Who has a passcode (PasscodePane) enters that instead of the password, unless
// they ask for the password, or the passcode was wrong too often. The two turn
// into each other as on the lock screen (desktop/lock): the dots draw apart
// into the field, the number buttons fade, and the clock and the person's name
// glide to where they belong (mix). At a monitor with a keyboard they are near
// the bottom, under a large clock.
//
// After four wrong ones in a row the next has to wait (TryWait, WaitPane), the
// passcode and the password each for themselves. PAM sees to it
// (desktop/greeter/pam/mfruitos-login); this shows how long.
//
// With several people, a row of their initials chooses who; with nobody to
// list, a field asks for the user name. The last person to log in is chosen
// first next time. Wrong passwords shake the field, or under Reduce Motion
// only show the message.
//
// An on-screen keyboard (ScreenKeyboard) comes up from the bottom edge, over
// the buttons in the corners: when a field is pressed and no keyboard is
// connected, or with the button on the left, always. Connecting a keyboard
// hides it. What does not fit above it makes room: the clock, and on a small
// screen the person's picture.
pragma ComponentBehavior: Bound
import QtCore
import QtQuick
import QtQuick.Templates as T
import MFruit
import MFruit.Greeter

FocusScope {
    id: screen

    readonly property alias client: greetd
    readonly property alias users: userModel
    readonly property alias power: powerItem
    readonly property alias passwordField: field
    readonly property alias nameField: nameInput
    readonly property alias passcodePane: pane
    property int currentUser: 0
    readonly property string userName: userModel.count > 0 ? userModel.nameAt(currentUser) : nameInput.text.trim()
    readonly property bool busy: greetd.state === GreetdClient.Authenticating
                                 || greetd.state === GreetdClient.Starting
                                 || greetd.state === GreetdClient.Started
    // The password was right: greetd is starting the session. The password
    // field gives way to a turning indicator until the greeter quits.
    readonly property bool welcoming: greetd.state === GreetdClient.Starting
                                      || greetd.state === GreetdClient.Started
    property string errorText: ""
    property string pendingAnswer: ""
    // The person has a passcode that can be used; they asked for the password,
    // or have to type it.
    property bool hasPasscode: false
    property bool usingPassword: false
    readonly property bool passcode: hasPasscode && !usingPassword
    // What would be typed has to wait.
    readonly property alias waits: tryWait
    readonly property bool held: !busy && (passcode ? tryWait.passcode : tryWait.password) > 0

    // From the passcode, 0, to the password, 1. Under Reduce Motion they only
    // fade, each in its place.
    property real mix: passcode ? 0 : 1
    readonly property real place: Theme.reduceMotion ? (passcode ? 0 : 1) : mix
    // What is there first does not move in.
    property bool settled: false

    Behavior on mix {
        enabled: screen.settled
        NumberAnimation { duration: Theme.reduceMotion ? Theme.motion.fade : Theme.motion.medium; easing.type: Theme.motion.easeInOut }
    }

    // The passcode's layout: under the person's name, or on a small screen that
    // is wider than high beside it, so that the buttons stay large.
    readonly property bool padShown: keyboards.touchScreen || !keyboards.connected
    readonly property bool padBeside: padShown && width > height && height < 800
    // Upright and small: the buttons need the picture's place.
    readonly property bool padCramped: padShown && !padBeside && height < 760
    // The list of people has their initials too: on a small screen it is
    // enough, and the picture makes room, but not beside the buttons.
    readonly property bool listOnly: userModel.count > 1 && height < 700
    readonly property bool passcodePicture: !padCramped && (!listOnly || padBeside)
    // A monitor and a keyboard: near the bottom.
    readonly property bool low: !padShown && height >= 600
    // How far the name is beside the buttons.
    readonly property real beside: padBeside ? 1 - place : 0
    // The buttons in the corner, where the screen is narrow.
    readonly property real corner: width < 720 ? powerRow.height + Theme.space.lg : 0

    // The person's picture, name and the like, as high as they are with the
    // passcode, with the password, and with the keyboard under that.
    readonly property real pictureHeight: 96 + card.spacing
    readonly property real nameHeight: card.height - (avatar.visible ? avatar.width + card.spacing : 0)
    readonly property real passcodeCard: nameHeight + (passcodePicture ? pictureHeight : 0)
    readonly property real passwordCard: nameHeight + (listOnly ? 0 : pictureHeight)
    readonly property real raisedCard: nameHeight + (avatar.fits && !listOnly ? pictureHeight : 0)
    // From them to what is typed.
    readonly property real gap: Theme.space.md
    readonly property real underClock: padCramped ? Theme.space.xs : Theme.space.md
    readonly property real clockEnd: clockFace.restingY + clockFace.height
    readonly property real roomUnderName: height - clockEnd - passcodeCard - underClock - gap - 2 * Theme.space.xs - corner

    // The middle of the dots or the field, from the top; and where the card is
    // over it, or beside it.
    readonly property real lowLine: height - Math.max(Theme.space.xs, height * 0.05) - corner - Theme.space.touchTarget
                                    - Theme.space.lg - Theme.space.md - field.height / 2
    readonly property real passcodeCardY: low ? lowLine - field.height / 2 - gap - passcodeCard
        : Math.max(clockEnd + underClock,
                   padBeside ? (height - passcodeCard) / 2
                             : Math.min((height - passcodeCard - gap - pane.height) / 2 + height * 0.04,
                                        clockEnd + underClock + roomUnderName - pane.height))
    readonly property real passcodeLine: low ? lowLine
        : padBeside ? (height - pane.height + pane.dotsHeight) / 2
                    : passcodeCardY + passcodeCard + gap + pane.dotsHeight / 2
    // A little under the middle, and under the clock on a small screen.
    readonly property real restingY: low ? lowLine - field.height / 2 - gap - passwordCard
        : Math.max((height - passwordCard - gap - field.height) / 2 + height * 0.08, clockEnd + Theme.space.xs)
    // Above the keyboard, and no higher than it must be. The way back to the
    // passcode stays when there is room for it.
    readonly property bool roomForLink: roomAboveKeyboard >= 260
    readonly property real raisedY: Math.max(Theme.space.xs, Math.min(restingY + passwordCard - raisedCard,
        roomAboveKeyboard - raisedCard - gap - field.height - Theme.space.xl
        - (hasPasscode && roomForLink ? Theme.space.touchTarget + Theme.space.xs : 0)))
    readonly property real passwordCardY: between(restingY, raisedY, keyboardUp)
    readonly property real passwordLine: between(restingY + passwordCard, raisedY + raisedCard, keyboardUp) + gap + field.height / 2

    readonly property real line: between(passcodeLine, passwordLine, place)
    // From the left: of the name and the clock, and of what is typed.
    readonly property real middle: width / 2 - width / 4 * beside
    readonly property real lineMiddle: width / 2 + width / 4 * beside

    function between(one: real, other: real, way: real): real {
        return one + (other - one) * way;
    }

    // How long the indicator turns at least, from the password found right.
    property int welcomeTime: 300
    // greetd has the session ready: it starts it once the greeter quits.
    property bool started: false
    // The indicator has turned long enough: the screen fades to black.
    readonly property bool leaving: started && !welcomeTimer.running

    property bool keyboardShown: false
    // How far it is up, 0 to 1; under Reduce Motion it fades in its place.
    property real keyboardUp: keyboardShown ? 1 : 0
    // The field that is typed into.
    readonly property T.TextField typingIn: nameInput.activeFocus ? nameInput : field
    readonly property real roomAboveKeyboard: height - keyboard.height

    Behavior on keyboardUp {
        NumberAnimation { duration: Theme.motion.medium > 0 ? Theme.motion.medium : Theme.motion.fade; easing.type: Theme.motion.easeInOut }
    }

    signal sessionStarted
    signal done

    // A field is pressed, to type into it.
    function wantKeyboard() {
        if (!keyboards.connected)
            keyboardShown = true;
    }

    // Enter or the round button: start a login with what is typed, or
    // answer greetd's question.
    function submit() {
        if (greetd.state === GreetdClient.Prompting) {
            const answer = field.text;
            field.clear();
            greetd.respond(answer);
            return;
        }
        if (held || (greetd.state !== GreetdClient.Idle && greetd.state !== GreetdClient.Failed))
            return;
        if (userName === "") {
            nameInput.forceActiveFocus();
            return;
        }
        errorText = "";
        pendingAnswer = field.text;
        field.clear();
        greetd.login(userName);
    }

    // Six digits: PAM asks for the password, and takes them for it.
    function submitPasscode() {
        if (greetd.state !== GreetdClient.Idle && greetd.state !== GreetdClient.Failed)
            return;
        pendingAnswer = pane.text;
        pane.clear();
        greetd.login(userName);
    }

    // Where the keys go.
    function typeHere() {
        if (held)
            waitPane.forceActiveFocus();
        else if (passcode)
            pane.forceActiveFocus();
        else
            (userModel.count > 0 ? field : nameInput).forceActiveFocus();
    }

    function usePassword(password: bool) {
        usingPassword = password;
        // In the same movement: no second press for it.
        keyboardShown = password && !held && !keyboards.connected;
        errorText = "";
        pane.errorText = "";
        pane.clear();
        field.clear();
        typeHere();
    }

    function lookForPasscode() {
        hasPasscode = userModel.passcodeAt(currentUser);
    }

    function chooseUser(row) {
        if (row === currentUser)
            return;
        greetd.cancel();
        pendingAnswer = "";
        errorText = "";
        field.clear();
        currentUser = row;
        lookForPasscode();
        usePassword(false);
    }

    onHeldChanged: {
        errorText = "";
        pane.errorText = "";
        pane.clear();
        field.clear();
        if (held)
            keyboardShown = false;
        typeHere();
    }

    Keys.onEscapePressed: {
        greetd.cancel();
        pendingAnswer = "";
        field.clear();
    }

    Component.onCompleted: {
        const last = userModel.indexOf(remembered.lastUser);
        currentUser = last >= 0 ? last : 0;
        lookForPasscode();
        typeHere();
        settled = true;
    }

    GreetdClient {
        id: greetd

        onStateChanged: {
            if (state === GreetdClient.Prompting) {
                // The first secret question is the password already typed.
                if (screen.pendingAnswer !== "" && promptSecret) {
                    const answer = screen.pendingAnswer;
                    screen.pendingAnswer = "";
                    respond(answer);
                } else {
                    // Something else than a passcode.
                    screen.usingPassword = true;
                    field.forceActiveFocus();
                }
            } else if (state === GreetdClient.Idle || state === GreetdClient.Failed) {
                screen.pendingAnswer = "";
            }
        }
        onLoginFailed: {
            screen.pendingAnswer = "";
            const passcode = screen.passcode;
            screen.lookForPasscode();
            tryWait.look();
            // It says so itself.
            if (screen.held)
                return;
            if (passcode && screen.hasPasscode) {
                pane.errorText = qsTr("Wrong passcode. Try again.");
                pane.shake();
                pane.forceActiveFocus();
                return;
            }
            if (passcode) {
                screen.usePassword(true);
                screen.errorText = qsTr("Too many wrong passcodes. Enter your password.");
                return;
            }
            screen.errorText = qsTr("Incorrect password. Try again.");
            if (!Theme.reduceMotion)
                shake.restart();
            field.forceActiveFocus();
        }
        onSessionStarted: {
            remembered.lastUser = screen.userName;
            remembered.sync();
            screen.started = true;
            screen.sessionStarted();
        }
    }

    onWelcomingChanged: {
        if (welcoming)
            welcomeTimer.restart();
    }
    onLeavingChanged: {
        if (leaving)
            fadeOut.start();
    }

    Timer {
        id: welcomeTimer

        interval: screen.welcomeTime
    }

    // To black (the greeter's window is black under the screen); fades keep
    // their time under Reduce Motion.
    NumberAnimation {
        id: fadeOut

        target: screen
        property: "opacity"
        to: 0
        duration: Theme.motion.fade
        easing.type: Theme.motion.easeInOut
        onFinished: screen.done()
    }

    UserModel {
        id: userModel
    }

    TryWait {
        id: tryWait

        // Nobody's, when the name is typed.
        person: userModel.uidAt(screen.currentUser)
        folder: userModel.passcodeFolder
    }

    Power {
        id: powerItem
    }

    Keyboards {
        id: keyboards

        onConnectedChanged: {
            if (connected)
                screen.keyboardShown = false;
        }
    }

    Settings {
        id: remembered

        property string lastUser: ""

        location: StandardPaths.writableLocation(StandardPaths.GenericConfigLocation) + "/mfruitos-greeter.conf"
    }

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0; color: Theme.color.background }
            GradientStop { position: 1; color: Qt.darker(Theme.color.accent, 3) }
        }
    }

    ClockFace {
        id: clockFace

        readonly property real restingY: Math.round(parent.height * (screen.padBeside ? 0.16 : 0.1))
        readonly property bool fits: y + height + Theme.space.xs <= screen.raisedY

        objectName: "clock"
        x: Math.round(screen.middle - width / 2)
        y: Math.round(parent.height * (0.1 + 0.06 * screen.beside))
        shortSide: Math.min(screen.width, screen.height)
        share: screen.low ? 0.17 : 0.12
        opacity: screen.welcoming || (screen.keyboardShown && !fits) ? 0 : 1

        Behavior on opacity {
            NumberAnimation { duration: Theme.motion.fade; easing.type: Theme.motion.easeOut }
        }
    }

    Column {
        id: card

        objectName: "card"

        x: Math.round(screen.middle - width / 2)
        y: Math.round(screen.between(screen.passcodeCardY, screen.passwordCardY, screen.place))
        width: screen.between(field.width, Math.min(field.width, screen.width / 2 - 2 * Theme.space.xs), screen.beside)
        spacing: Theme.space.md

        // Everyone who can log in, when there is more than one.
        Row {
            objectName: "userRow"
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Theme.space.sm
            visible: userModel.count > 1

            Repeater {
                model: userModel

                T.AbstractButton {
                    id: chip

                    required property int index
                    required property string realName
                    required property string initials

                    width: 44
                    height: 44
                    Accessible.name: realName
                    onClicked: screen.chooseUser(index)

                    background: Rectangle {
                        radius: width / 2
                        color: chip.index === screen.currentUser ? Theme.color.accent : Theme.color.secondaryFill
                        border.width: chip.visualFocus ? 2 : 0
                        border.color: Theme.color.focusRing
                    }
                    contentItem: Label {
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        textStyle: Theme.type.headline
                        color: chip.index === screen.currentUser ? Theme.color.accentLabel : Theme.color.label
                        text: chip.initials
                    }
                }
            }
        }

        Rectangle {
            id: avatar

            objectName: "avatar"
            // With everything under it, it needs this much above the keyboard.
            readonly property bool fits: screen.roomAboveKeyboard >= 330

            anchors.horizontalCenter: parent.horizontalCenter
            width: 96 * screen.between(screen.passcodePicture ? 1 : 0, screen.listOnly ? 0 : 1, screen.place) * (fits ? 1 : 1 - screen.keyboardUp)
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
                font.pixelSize: 38
                scale: parent.width / 96
                font.weight: Font.DemiBold
                color: "white"
                text: userModel.count > 0 ? userModel.initialsAt(screen.currentUser) : "?"
            }
        }

        Label {
            objectName: "userName"
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            textStyle: Theme.type.title2
            elide: Text.ElideRight
            visible: userModel.count > 0
            text: userModel.realNameAt(screen.currentUser)
        }

        // Nobody to list: ask for the name.
        T.TextField {
            id: nameInput

            objectName: "nameField"
            width: parent.width
            height: Theme.space.touchTarget
            visible: userModel.count === 0
            leftPadding: Theme.space.md
            rightPadding: Theme.space.md
            color: Theme.color.label
            font: Theme.type.body.font
            verticalAlignment: TextInput.AlignVCenter
            placeholderText: qsTr("User name")
            inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
            enabled: !screen.busy
            Accessible.name: placeholderText
            KeyNavigation.tab: field
            onPressed: screen.wantKeyboard()
            onAccepted: field.forceActiveFocus()

            background: Rectangle {
                radius: height / 2
                color: Theme.color.tertiaryFill
                border.width: nameInput.activeFocus ? 2 : 1
                border.color: nameInput.activeFocus ? Theme.color.focusRing : Theme.color.separator

                Label {
                    x: nameInput.leftPadding
                    anchors.verticalCenter: parent.verticalCenter
                    visible: nameInput.text === ""
                    color: Theme.color.placeholder
                    text: nameInput.placeholderText
                }
            }
        }
    }

    PasswordField {
        id: field

        property real shakeOffset: 0

        objectName: "passwordField"
        x: Math.round(screen.lineMiddle - width / 2 + shakeOffset)
        y: Math.round(screen.line - height / 2)
        visible: !screen.passcode || screen.mix > 0
        active: !screen.passcode
        opening: screen.mix
        busy: screen.busy
        fadedOut: screen.welcoming || screen.held
        revealed: greetd.state === GreetdClient.Prompting && !greetd.promptSecret
        placeholderText: greetd.state === GreetdClient.Prompting && screen.pendingAnswer === "" && greetd.prompt !== ""
                         ? greetd.prompt.replace(/:\s*$/, "") : qsTr("Password")
        onPressed: screen.wantKeyboard()
        onTextEdited: screen.errorText = ""
        onSubmitted: screen.submit()
    }

    Label {
        objectName: "message"
        x: Math.round((parent.width - width) / 2)
        y: field.y + field.height + Theme.space.xs
        width: Math.min(360, parent.width - 2 * Theme.space.md)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        textStyle: Theme.type.footnote
        color: screen.errorText !== "" || greetd.state === GreetdClient.Failed ? Theme.color.danger : Theme.color.secondaryLabel
        text: screen.errorText !== "" ? screen.errorText : greetd.message
        visible: text !== "" && !screen.passcode && !screen.held
    }

    LinkButton {
        objectName: "usePasscode"
        x: Math.round((parent.width - width) / 2)
        y: field.y + field.height + Theme.space.xs + Theme.space.lg
        opacity: screen.welcoming ? 0 : field.filled * (screen.roomForLink ? 1 : 1 - screen.keyboardUp)
        visible: screen.hasPasscode && (screen.usingPassword || screen.mix > 0) && !screen.held
        enabled: screen.usingPassword && (screen.roomForLink || !screen.keyboardShown) && !screen.busy
                 && greetd.state !== GreetdClient.Prompting
        text: qsTr("Use Passcode")
        onClicked: screen.usePassword(false)
    }

    PasscodePane {
        id: pane

        objectName: "passcodePane"
        x: Math.round(screen.lineMiddle - width / 2)
        y: Math.round(screen.line - dotsHeight / 2)
        visible: screen.passcode || screen.mix < 1
        active: screen.passcode
        gone: screen.mix
        padShown: screen.padShown
        room: screen.padBeside ? screen.height - 2 * Theme.space.xs : screen.roomUnderName
        // What PAM says, or that greetd does not answer.
        hint: greetd.state === GreetdClient.Failed && greetd.message !== "" ? greetd.message
              : padShown ? "" : qsTr("Type your passcode")
        busy: screen.busy
        fadedOut: screen.welcoming || screen.held
        onSubmitted: screen.submitPasscode()
        onUsePassword: screen.usePassword(true)
    }

    // Under the person's name, or beside it.
    WaitPane {
        id: waitPane

        objectName: "waitPane"
        x: Math.round(screen.lineMiddle - width / 2)
        y: Math.round(screen.beside > 0 ? (parent.height - height) / 2 : card.y + card.height + screen.gap)
        room: screen.beside > 0 ? parent.height
                                : parent.height - card.y - card.height - screen.gap - Theme.space.xs - screen.corner
        remaining: screen.held ? (screen.passcode ? tryWait.passcode : tryWait.password) : 0
        takes: screen.passcode ? tryWait.passcodeTakes : tryWait.passwordTakes
        other: screen.passcode ? (tryWait.password > 0 ? "" : qsTr("Use Password"))
                               : (!screen.hasPasscode || tryWait.passcode > 0 ? "" : qsTr("Use Passcode"))
        onUseOther: screen.usePassword(screen.passcode)
    }

    // Where the password field or the dots were, once it is right.
    ActivityIndicator {
        objectName: "welcome"
        x: Math.round(screen.lineMiddle - width / 2)
        y: Math.round(screen.line - height / 2)
        color: Theme.color.label
        running: screen.welcoming
        opacity: screen.welcoming ? 1 : 0
        visible: opacity > 0

        Behavior on opacity {
            NumberAnimation { duration: Theme.motion.fade; easing.type: Theme.motion.easeOut }
        }
    }

    SequentialAnimation {
        id: shake

        loops: 1
        NumberAnimation { target: field; property: "shakeOffset"; to: -12; duration: 50 }
        NumberAnimation { target: field; property: "shakeOffset"; to: 12; duration: 80 }
        NumberAnimation { target: field; property: "shakeOffset"; to: -8; duration: 70 }
        NumberAnimation { target: field; property: "shakeOffset"; to: 6; duration: 60 }
        NumberAnimation { target: field; property: "shakeOffset"; to: 0; duration: 50 }
    }

    component PowerButton: T.AbstractButton {
        id: button

        implicitWidth: Math.max(72, contentItem.implicitWidth)
        implicitHeight: Theme.space.touchTarget
        contentItem: Label {
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            textStyle: Theme.type.callout
            color: button.pressed ? Theme.color.secondaryLabel : Theme.color.label
            text: button.text
        }
        background: Rectangle {
            radius: height / 2
            color: button.hovered || button.visualFocus ? Theme.color.tertiaryFill : "transparent"
            border.width: button.visualFocus ? 2 : 0
            border.color: Theme.color.focusRing
        }
    }

    Row {
        id: powerRow

        objectName: "powerRow"
        // On the left while the number buttons are on the right.
        x: Math.round(screen.between(parent.width - width - Theme.space.xl, screen.width / 4 - width / 2, screen.beside))
        anchors.bottom: parent.bottom
        anchors.bottomMargin: screen.between(Theme.space.xl, Theme.space.xs, screen.beside)
        spacing: Theme.space.xs
        enabled: !screen.welcoming && !screen.keyboardShown
        opacity: screen.welcoming || screen.keyboardShown ? 0 : 1

        Behavior on opacity {
            NumberAnimation { duration: Theme.motion.fade; easing.type: Theme.motion.easeOut }
        }

        PowerButton {
            objectName: "restartButton"
            visible: powerItem.canReboot
            text: qsTr("Restart")
            onClicked: powerItem.reboot()
        }
        PowerButton {
            objectName: "shutDownButton"
            visible: powerItem.canPowerOff
            text: qsTr("Shut Down")
            onClicked: powerItem.powerOff()
        }
    }

    T.AbstractButton {
        id: keyboardButton

        objectName: "keyboardButton"
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: Theme.space.xl
        width: Theme.space.touchTarget
        height: width
        // The field keeps the focus.
        focusPolicy: Qt.TabFocus
        enabled: !screen.welcoming && !screen.passcode && !screen.held
        visible: !screen.keyboardShown && (!screen.passcode || screen.mix > 0)
        opacity: screen.welcoming || screen.held ? 0 : field.filled * (1 - screen.keyboardUp)
        text: qsTr("Keyboard")
        Accessible.name: text
        onClicked: {
            screen.typingIn.forceActiveFocus();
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
            color: keyboardButton.hovered || keyboardButton.visualFocus ? Theme.color.tertiaryFill : "transparent"
            border.width: keyboardButton.visualFocus ? 2 : 0
            border.color: Theme.color.focusRing
        }
    }

    ScreenKeyboard {
        id: keyboard

        objectName: "keyboard"
        width: parent.width
        height: implicitHeight
        y: Math.round(parent.height - height * (Theme.reduceMotion ? 1 : screen.keyboardUp))
        opacity: screen.welcoming ? 0 : Theme.reduceMotion ? screen.keyboardUp : 1
        visible: screen.keyboardUp > 0
        enabled: screen.keyboardShown && !screen.busy
        shortSide: Math.min(screen.width, screen.height)
        target: screen.typingIn
        returnText: screen.typingIn === nameInput ? qsTr("Next") : qsTr("Log In")
        onTyped: screen.errorText = ""
        onReturned: {
            if (screen.typingIn === nameInput)
                field.forceActiveFocus();
            else
                screen.submit();
        }
        onHideRequested: screen.keyboardShown = false
        onVisibleChanged: {
            if (!visible)
                reset();
        }

        Behavior on opacity {
            NumberAnimation { duration: Theme.motion.fade; easing.type: Theme.motion.easeOut }
        }
    }
}
