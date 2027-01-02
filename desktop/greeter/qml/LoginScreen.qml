// The mFruit OS login screen: who logs in, their password, the time, and
// Restart and Shut Down. It logs in through greetd (client)
// and emits sessionStarted when greetd has the user's session ready. Once the
// password is right, everything else fades, and an
// indicator turns where the field was, under the person's name,
// for welcomeTime at least, so it is seen: greetd is ready within a moment.
// Then the whole screen fades to black and it emits done: the greeter quits
// and greetd starts the session, whose first picture comes up from black.
//
// It is laid out as the lock screen (desktop/lock), with the person's name
// where that says what to enter (EntryPlaces). On a touch screen, or with no
// keyboard, the name, the dots and the number buttons are in the middle, and
// the time is small, at the top right. At a monitor with a keyboard the
// person's picture, name and a field are near the bottom, under a large clock.
//
// Who has a passcode (PasscodePane) enters that instead of the password, unless
// they ask for the password, or the passcode was wrong too often. The two turn
// into each other as on the lock screen: the dots draw apart
// into the field while the number buttons fade (mix).
//
// After four wrong ones in a row the next has to wait (TryWait, WaitPane), the
// passcode and the password each for themselves. PAM sees to it
// (desktop/greeter/pam/mfruitos-login); this shows how long.
//
// Change User, at the top left, lists who can log in, and last Other User, for
// whom a field asks for the user name, as it does with nobody to
// list. The last person to log in is chosen
// first next time. Wrong passwords shake the field, or under Reduce Motion
// only show the message.
//
// An on-screen keyboard (ScreenKeyboard) comes up from the bottom edge, over
// the buttons in the corners: when a field is pressed and no keyboard is
// connected, or with the button on the left, always. Connecting a keyboard
// hides it. What does not fit above it makes room.
pragma ComponentBehavior: Bound
import QtCore
import QtQuick
import QtQuick.Shapes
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
    // Somebody who is not in the list, or there is none: the name is typed.
    property bool otherUser: false
    readonly property bool namesItself: otherUser || userModel.count === 0
    readonly property string userName: namesItself ? nameInput.text.trim() : userModel.nameAt(currentUser)
    // The list of people is open.
    property bool choosing: false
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

    // Number buttons, and the layout of a tablet.
    readonly property bool padShown: keyboards.touchScreen || !keyboards.connected
    // From the screen's edges to what is in its corners.
    readonly property real margin: Math.min(width, height) < 600 ? Theme.space.xs : Theme.space.xl
    readonly property bool narrow: width < 720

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
            (namesItself ? nameInput : field).forceActiveFocus();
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
        hasPasscode = !otherUser && userModel.passcodeAt(currentUser);
    }

    // Somebody in the list, or -1 for who is not.
    function chooseUser(row: int) {
        choosing = false;
        if (row === currentUser && !otherUser || row < 0 && otherUser) {
            typeHere();
            return;
        }
        greetd.cancel();
        pendingAnswer = "";
        nameInput.clear();
        otherUser = row < 0;
        if (!otherUser)
            currentUser = row;
        lookForPasscode();
        usePassword(false);
    }

    function openList() {
        keyboardShown = false;
        choosing = true;
        userList.forceActiveFocus();
    }

    function closeList() {
        choosing = false;
        typeHere();
    }

    onHeldChanged: {
        errorText = "";
        pane.errorText = "";
        pane.clear();
        field.clear();
        if (held)
            keyboardShown = false;
        // The list of people keeps the keys.
        if (!choosing)
            typeHere();
    }

    Keys.onEscapePressed: {
        if (choosing) {
            closeList();
            return;
        }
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

    onBusyChanged: {
        if (busy)
            choosing = false;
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
        person: userModel.uidAt(screen.otherUser ? -1 : screen.currentUser)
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

    EntryPlaces {
        id: places

        height: screen.height
        paneHeight: pane.height
        dotsHeight: pane.dotsHeight
        fieldHeight: field.height
        titleHeight: card.height
        messageHeight: message.height
        keyboardHeight: keyboard.height
        padShown: screen.padShown
        hasPasscode: screen.hasPasscode
        place: screen.place
        keyboardUp: screen.keyboardUp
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

        readonly property bool fits: y + height + Theme.space.xs <= card.y

        objectName: "clock"
        x: Math.round((parent.width - width) / 2)
        y: Math.round(parent.height * 0.1)
        shortSide: Math.min(screen.width, screen.height)
        share: 0.17
        visible: !screen.padShown
        opacity: screen.welcoming || (screen.keyboardShown && !fits) ? 0 : 1

        Behavior on opacity {
            NumberAnimation { duration: Theme.motion.fade; easing.type: Theme.motion.easeOut }
        }
    }

    // Who it is. With the number buttons only the name, over them.
    Column {
        id: card

        objectName: "card"
        x: Math.round((parent.width - width) / 2)
        y: screen.padShown ? places.titleY : Math.round(places.line - field.height / 2 - Theme.space.md - height)
        // Between what is in the corners, where it is as high as they are.
        width: Math.min(300, screen.width - 2 * (y < changeUser.y + changeUser.height && changeUser.visible
                                                 ? changeUser.x + changeUser.width + Theme.space.xs : Theme.space.md))
        spacing: Theme.space.xs

        Avatar {
            objectName: "avatar"

            // It makes room for the time, and above the keyboard.
            readonly property real full: !screen.padShown && screen.height >= 480 ? 72 : 0

            anchors.horizontalCenter: parent.horizontalCenter
            width: full * (1 - (places.roomAboveKeyboard >= 330 ? 0 : screen.keyboardUp))
            visible: width > 0
            initials: screen.namesItself ? "?" : userModel.initialsAt(screen.currentUser)
            picture: screen.namesItself ? "" : userModel.pictureAt(screen.currentUser)
        }

        Label {
            objectName: "userName"
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            textStyle: screen.padShown ? Theme.type.title3 : Theme.type.headline
            elide: Text.ElideRight
            visible: !screen.namesItself
            text: userModel.realNameAt(screen.currentUser)
        }

        // Not in the list: ask for the name.
        T.TextField {
            id: nameInput

            objectName: "nameField"
            width: parent.width
            height: Theme.space.touchTarget
            visible: screen.namesItself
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
        x: Math.round((parent.width - width) / 2 + shakeOffset)
        y: Math.round(places.line - height / 2)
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
        id: message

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
        opacity: screen.welcoming ? 0 : field.filled * (places.roomForLink ? 1 : 1 - screen.keyboardUp)
        visible: screen.hasPasscode && (screen.usingPassword || screen.mix > 0) && !screen.held
        enabled: screen.usingPassword && (places.roomForLink || !screen.keyboardShown) && !screen.busy
                 && greetd.state !== GreetdClient.Prompting
        text: qsTr("Use Passcode")
        onClicked: screen.usePassword(false)
    }

    PasscodePane {
        id: pane

        objectName: "passcodePane"
        x: Math.round((parent.width - width) / 2)
        y: Math.round(places.line - dotsHeight / 2)
        visible: screen.passcode || screen.mix < 1
        active: screen.passcode
        gone: screen.mix
        padShown: screen.padShown
        room: screen.height - places.titleRoom - 2 * Theme.space.xs
        // What PAM says, or that greetd does not answer.
        hint: greetd.state === GreetdClient.Failed && greetd.message !== "" ? greetd.message
              : padShown ? qsTr("Enter your passcode") : qsTr("Type your passcode")
        busy: screen.busy
        fadedOut: screen.welcoming || screen.held
        onSubmitted: screen.submitPasscode()
        onUsePassword: screen.usePassword(true)
    }

    // Under the person's name: in the middle as on a tablet, or where the field
    // is.
    WaitPane {
        id: waitPane

        readonly property real under: card.y + card.height + Theme.space.md

        objectName: "waitPane"
        x: Math.round((parent.width - width) / 2)
        y: Math.round(screen.padShown ? Math.max(under, (parent.height - height) / 2) : under)
        width: Math.min(implicitWidth, screen.width - 2 * Theme.space.md)
        room: parent.height - under - Theme.space.xs - (screen.narrow ? powerRow.height + screen.margin : 0)
        remaining: screen.held ? (screen.passcode ? tryWait.passcode : tryWait.password) : 0
        takes: screen.passcode ? tryWait.passcodeTakes : tryWait.passwordTakes
        other: screen.passcode ? (tryWait.password > 0 ? "" : qsTr("Use Password"))
                               : (!screen.hasPasscode || tryWait.passcode > 0 ? "" : qsTr("Use Passcode"))
        onUseOther: screen.usePassword(screen.passcode)
    }

    // Where the password field or the dots were, once it is right.
    ActivityIndicator {
        objectName: "welcome"
        x: Math.round((parent.width - width) / 2)
        y: Math.round(places.line - height / 2)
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

    readonly property string personPath: "M12 11.5 A3.9 3.9 0 1 1 12.01 11.5 Z M4.5 20 C4.5 16.4 7.8 14.8 12 14.8 C16.2 14.8 19.5 16.4 19.5 20"

    // An icon that only the login screen has, on Glyph's grid of 24 by 24.
    component Drawing: Shape {
        property real size: 24
        property alias path: svg.path
        property alias color: stroke.strokeColor

        width: 24
        height: 24
        scale: size / 24
        transformOrigin: Item.TopLeft
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            id: stroke

            strokeColor: Theme.color.label
            strokeWidth: 2
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin

            PathSvg {
                id: svg
            }
        }
    }

    // A button in a corner: its icon, and its name beside that where there is
    // room.
    component CornerButton: T.AbstractButton {
        id: button

        property string drawing: ""
        property bool named: true

        implicitWidth: named ? symbol.width + Theme.space.xs + label.implicitWidth + 2 * Theme.space.sm : implicitHeight
        implicitHeight: Theme.space.touchTarget
        focusPolicy: Qt.TabFocus
        Accessible.name: text
        Keys.onReturnPressed: click()
        Keys.onEnterPressed: click()

        contentItem: Item {
            opacity: button.pressed ? 0.6 : 1

            Item {
                id: symbol

                x: button.named ? Theme.space.sm : (parent.width - width) / 2
                anchors.verticalCenter: parent.verticalCenter
                width: 20
                height: 20

                Drawing {
                    size: 20
                    path: button.drawing
                }
            }
            Label {
                id: label

                anchors.left: symbol.right
                anchors.leftMargin: Theme.space.xs
                anchors.verticalCenter: parent.verticalCenter
                visible: button.named
                textStyle: Theme.type.callout
                text: button.text
            }
        }
        background: Rectangle {
            radius: height / 2
            color: button.pressed ? Theme.color.fill
                 : button.hovered || button.visualFocus ? Theme.color.secondaryFill : Theme.color.quaternaryFill
            border.width: button.visualFocus ? 2 : 0
            border.color: Theme.color.focusRing
        }
    }

    CornerButton {
        id: changeUser

        objectName: "changeUser"
        x: screen.margin
        y: screen.margin
        drawing: screen.personPath
        text: qsTr("Change User")
        // Beside the large clock a small screen has room for the icon only.
        named: screen.padShown ? screen.width >= 560 || screen.height >= 560 : !screen.narrow
        visible: userModel.count > 0
        enabled: !screen.busy
        opacity: screen.welcoming ? 0 : 1
        onClicked: {
            if (screen.choosing)
                screen.closeList();
            else
                screen.openList();
        }

        Behavior on opacity {
            NumberAnimation { duration: Theme.motion.fade; easing.type: Theme.motion.easeOut }
        }
    }

    // The time, where the number buttons have the middle.
    Label {
        objectName: "smallClock"
        anchors.right: parent.right
        anchors.rightMargin: screen.margin + Theme.space.xs
        y: Math.round(changeUser.y + (changeUser.height - height) / 2)
        textStyle: Theme.type.headline
        visible: screen.padShown
        opacity: screen.welcoming ? 0 : 1
        text: (screen.narrow ? "" : clockFace.dateText + "   ") + clockFace.timeText

        Behavior on opacity {
            NumberAnimation { duration: Theme.motion.fade; easing.type: Theme.motion.easeOut }
        }
    }

    Row {
        id: powerRow

        objectName: "powerRow"
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: screen.margin
        spacing: Theme.space.xs
        enabled: !screen.welcoming && !screen.keyboardShown
        opacity: screen.welcoming || screen.keyboardShown ? 0 : 1

        Behavior on opacity {
            NumberAnimation { duration: Theme.motion.fade; easing.type: Theme.motion.easeOut }
        }

        CornerButton {
            objectName: "restartButton"
            visible: powerItem.canReboot
            named: !screen.narrow
            drawing: "M19.5 12 A7.5 7.5 0 1 1 17 6.4 M17.3 2.6 V6.8 H13.1"
            text: qsTr("Restart")
            onClicked: powerItem.reboot()
        }
        CornerButton {
            objectName: "shutDownButton"
            visible: powerItem.canPowerOff
            named: !screen.narrow
            drawing: "M12 3 V11.5 M7.2 6 A8 8 0 1 0 16.8 6"
            text: qsTr("Shut Down")
            onClicked: powerItem.powerOff()
        }
    }

    T.AbstractButton {
        id: keyboardButton

        objectName: "keyboardButton"
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: screen.margin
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

    // Beside the list: a press closes it, and does nothing else.
    MouseArea {
        anchors.fill: parent
        enabled: screen.choosing
        visible: enabled
        onPressed: screen.closeList()
    }

    // Everyone who can log in, under the button that opens it.
    FocusScope {
        id: userList

        objectName: "userList"
        x: changeUser.x
        y: changeUser.y + changeUser.height + Theme.space.xs
        width: Math.min(280, screen.width - 2 * screen.margin)
        height: Math.min(people.contentHeight + 2 * Theme.space.xs, screen.height - y - screen.margin)
        enabled: screen.choosing
        opacity: screen.choosing ? 1 : 0
        visible: screen.choosing || opacity > 0
        scale: Theme.reduceMotion ? 1 : 0.94 + 0.06 * opacity
        transformOrigin: Item.TopLeft

        Behavior on opacity {
            NumberAnimation { duration: Theme.motion.fade; easing.type: Theme.motion.easeOut }
        }

        Rectangle {
            anchors.fill: parent
            radius: Theme.radius.lg
            color: Theme.color.secondaryBackground
            border.width: 1
            border.color: Theme.color.separator
        }

        ListView {
            id: people

            anchors.fill: parent
            anchors.margins: Theme.space.xs
            focus: true
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            keyNavigationEnabled: true
            currentIndex: screen.otherUser ? count : screen.currentUser
            model: userModel
            delegate: PersonRow {
                required property int index
                required property string name
                required property string realName
                required property string initials
                required property url picture

                objectName: "person " + name
                text: realName
                mark: initials
                face: picture
                chosen: !screen.namesItself && index === screen.currentUser
                onClicked: screen.chooseUser(index)
            }
            footer: PersonRow {
                objectName: "person other"
                text: qsTr("Other User\u2026")
                chosen: screen.otherUser
                onClicked: screen.chooseUser(-1)
            }
        }
    }

    component PersonRow: T.AbstractButton {
        id: row

        // Their initials, or an icon without.
        property string mark: ""
        property url face
        property bool chosen: false

        width: ListView.view ? ListView.view.width : people.width
        height: 48
        focusPolicy: Qt.TabFocus
        Accessible.name: text
        Keys.onReturnPressed: click()
        Keys.onEnterPressed: click()

        contentItem: Item {
            Rectangle {
                id: circle

                x: Theme.space.xs
                anchors.verticalCenter: parent.verticalCenter
                width: 32
                height: 32
                radius: 16
                color: row.chosen ? Theme.color.accent : Theme.color.fill

                Label {
                    anchors.centerIn: parent
                    visible: row.mark !== ""
                    textStyle: Theme.type.footnote
                    color: row.chosen ? Theme.color.accentLabel : Theme.color.label
                    text: row.mark
                }
                Drawing {
                    x: 7
                    y: 7
                    visible: row.mark === ""
                    size: 18
                    path: screen.personPath
                    color: row.chosen ? Theme.color.accentLabel : Theme.color.label
                }
                // Over the circle, when they have one.
                Avatar {
                    anchors.fill: parent
                    visible: pictured
                    picture: row.face
                }
            }
            Label {
                anchors.left: circle.right
                anchors.leftMargin: Theme.space.sm
                anchors.right: check.left
                anchors.rightMargin: Theme.space.xs
                anchors.verticalCenter: parent.verticalCenter
                textStyle: Theme.type.body
                elide: Text.ElideRight
                text: row.text
            }
            Glyph {
                id: check

                anchors.right: parent.right
                anchors.rightMargin: Theme.space.sm
                anchors.verticalCenter: parent.verticalCenter
                name: "checkmark"
                size: 16
                opacity: row.chosen ? 1 : 0
            }
        }
        background: Rectangle {
            radius: Theme.radius.md
            color: row.pressed ? Theme.color.fill : row.hovered || row.activeFocus ? Theme.color.tertiaryFill : "transparent"
        }
    }
}
