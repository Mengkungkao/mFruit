// What a locked desktop shows: the time and the date, who is logged in, and
// their password. It looks as the login screen does (desktop/greeter), with
// the same clock, field and on-screen keyboard (desktop/common/qml/login). Nothing
// of the desktop shows, and there is no Restart or Shut Down, which would lose
// what is open.
//
// Who has a passcode (PasscodePane) enters that instead, unless they ask for
// the password, or it was wrong too often.
//
// A wrong password shakes the field, or under Reduce Motion only shows the
// message. The on-screen keyboard comes up when the field is pressed and no
// keyboard is connected, or always when the person chose so on Settings'
// Accessibility page, and with the button at the bottom left.
import QtQuick
import QtQuick.Templates as T
import MFruit

FocusScope {
    id: screen

    required property PasswordCheck check
    required property string realName
    required property string initials

    readonly property bool busy: check.checking || check.done
    property string errorText: ""
    // The person asked for the password, or has to type it.
    property bool usingPassword: false
    // What is being checked is a passcode.
    property bool passcodeEntered: false
    readonly property bool passcode: check.passcode && !usingPassword

    // The passcode's layout: under the person's name, or on a small screen that
    // is wider than high beside it, so that the buttons stay large.
    readonly property bool padShown: keyboards.touchScreen || !keyboards.connected || access.keyboardAlways
    readonly property real roomUnderName: height - clockFace.y - clockFace.height - card.height
                                          - underClock - Theme.space.md - 2 * Theme.space.xs
    readonly property bool beside: passcode && padShown && width > height && height < 800
    // Upright and small: the buttons need the picture's place.
    readonly property bool cramped: passcode && padShown && !beside && height < 760
    readonly property real underClock: cramped ? Theme.space.xs : Theme.space.md
    readonly property real middle: beside ? width / 4 : width / 2

    property bool keyboardShown: false
    // How far it is up, 0 to 1; under Reduce Motion it fades in its place.
    property real keyboardUp: keyboardShown ? 1 : 0
    readonly property real roomAboveKeyboard: height - keyboard.height

    Behavior on keyboardUp {
        NumberAnimation { duration: Theme.motion.fade; easing.type: Theme.motion.easeInOut }
    }

    function submit() {
        if (busy)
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
        if (passcode)
            pane.forceActiveFocus();
        else
            field.forceActiveFocus();
    }

    function usePassword(password: bool) {
        usingPassword = password;
        keyboardShown = false;
        errorText = "";
        pane.errorText = "";
        pane.clear();
        field.clear();
        typeHere();
    }

    Keys.onEscapePressed: {
        errorText = "";
        field.clear();
    }

    Component.onCompleted: typeHere()

    Connections {
        target: screen.check

        function onRejected(wrong) {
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

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0; color: Theme.color.background }
            GradientStop { position: 1; color: Qt.darker(Theme.color.accent, 3) }
        }
    }

    ClockFace {
        id: clockFace

        readonly property bool fits: y + height + Theme.space.xs <= card.raisedY

        objectName: "clock"
        x: Math.round(screen.middle - width / 2)
        y: Math.round(parent.height * (screen.beside ? 0.16 : 0.1))
        shortSide: Math.min(screen.width, screen.height)
        opacity: screen.keyboardShown && !fits ? 0 : 1

        Behavior on opacity {
            NumberAnimation { duration: Theme.motion.fade; easing.type: Theme.motion.easeOut }
        }
    }

    Column {
        id: card

        objectName: "card"

        // A little under the middle, and under the clock on a small screen,
        // where everything still has to fit.
        readonly property real restingY: screen.passcode ? passcodeY : Math.round(Math.max(Theme.space.xs, Math.min(
            Math.max((screen.height - height) / 2 + screen.height * 0.08,
                     clockFace.y + clockFace.height + Theme.space.xs),
            screen.height - height - Theme.space.xs)))
        // With the passcode's buttons under it, or beside them.
        readonly property real passcodeY: Math.round(Math.max(clockFace.y + clockFace.height + screen.underClock,
            screen.beside ? (screen.height - height) / 2
                          : Math.min((screen.height - height - Theme.space.md - pane.height) / 2 + screen.height * 0.04,
                                     clockFace.y + clockFace.height + screen.underClock + screen.roomUnderName - pane.height)))
        // Above the keyboard, and no higher than it must be.
        readonly property real raisedY: Math.max(Theme.space.xs, Math.min(restingY,
                                                 screen.roomAboveKeyboard - height - Theme.space.xl))

        x: Math.round(screen.middle - width / 2)
        y: Math.round(restingY + (raisedY - restingY) * screen.keyboardUp)
        width: screen.beside ? Math.min(field.width, screen.width / 2 - 2 * Theme.space.xs) : field.width
        spacing: Theme.space.md

        Rectangle {
            objectName: "avatar"
            // With everything under it, it needs this much above the keyboard,
            // and under the clock without one.
            readonly property bool fits: screen.roomAboveKeyboard >= 330
            readonly property bool fitsUnderClock: screen.height >= 400

            anchors.horizontalCenter: parent.horizontalCenter
            width: !fitsUnderClock || screen.cramped ? 0 : fits ? 96 : 96 * (1 - screen.keyboardUp)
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
                text: screen.initials
            }
        }

        Label {
            objectName: "userName"
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            textStyle: Theme.type.title2
            elide: Text.ElideRight
            text: screen.realName
        }

        PasswordField {
            id: field

            property real shakeOffset: 0

            objectName: "passwordField"
            visible: !screen.passcode
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.horizontalCenterOffset: shakeOffset
            width: Math.min(implicitWidth, screen.width - 2 * Theme.space.md)
            submitText: qsTr("Unlock")
            busy: screen.busy
            onPressed: {
                if (!keyboards.connected || access.keyboardAlways)
                    screen.keyboardShown = true;
            }
            onTextEdited: screen.errorText = ""
            onSubmitted: screen.submit()
        }

        Label {
            objectName: "message"
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            textStyle: Theme.type.footnote
            color: Theme.color.danger
            text: screen.errorText
            visible: text !== "" && !screen.passcode
        }

        LinkButton {
            objectName: "usePasscode"
            anchors.horizontalCenter: parent.horizontalCenter
            visible: screen.check.passcode && screen.usingPassword && !screen.keyboardShown
            enabled: !screen.busy
            text: qsTr("Use Passcode")
            onClicked: screen.usePassword(false)
        }
    }

    PasscodePane {
        id: pane

        objectName: "passcodePane"
        x: Math.round((screen.beside ? screen.width * 3 / 4 : screen.width / 2) - width / 2)
        y: Math.round(screen.beside ? (screen.height - height) / 2 : card.y + card.height + Theme.space.md)
        visible: screen.passcode
        padShown: screen.padShown
        room: screen.beside ? screen.height - 2 * Theme.space.xs : screen.roomUnderName
        busy: screen.busy
        onSubmitted: screen.submitPasscode()
        onUsePassword: screen.usePassword(true)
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
        visible: !screen.keyboardShown && !screen.passcode
        opacity: 1 - screen.keyboardUp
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
        opacity: Theme.reduceMotion ? screen.keyboardUp : 1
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
