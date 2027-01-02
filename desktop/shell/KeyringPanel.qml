// What KeyringScreen shows while the saved passwords, or another secret, are
// to be opened: what for, a field for the password with a round button that
// submits it, and Cancel. Who has a passcode that opens them (takesPasscode)
// gets six dots and number buttons in place of the field, as on the lock
// screen, and a line that changes to the other one. In the middle of a small or a large screen, upright
// or lying.
//
//     KeyringPanel {
//         title: "Unlock Saved Passwords"
//         message: "An app wants to use the passwords saved on this computer."
//         onAnswered: (text, ticked, passcode) => agent.answer(text, ticked, passcode)
//     }
//
// A program can also ask for a new password, which is typed twice, or only
// whether to go on. Enter submits and Escape cancels, also while an answer is
// being checked. After too many wrong passcodes the next one waits (waits, in
// seconds), and the password can be typed meanwhile. In less room than it needs (above an on-screen keyboard on a
// small screen) it leaves out the lock, then the message, then the number
// buttons, which the keyboard has too.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import MFruit

FocusScope {
    id: panel

    property string title: ""
    property string message: ""
    // A new password, typed twice; or only yes or no.
    property bool isNew: false
    property bool confirms: false
    // A box to tick, if there is a text for it.
    property string choice: ""
    property bool ticked: false
    property string continueText: ""
    property string cancelText: ""
    property bool takesPasscode: false
    property bool prefersPassword: false
    // Number buttons, for a finger.
    property bool padShown: true
    property int waits: 0
    property int waitTakes: 0
    property bool checking: false
    property string problem: ""
    // The two new ones are not the same.
    property bool different: false

    readonly property bool byPasscode: takesPasscode && !prefersPassword && !isNew && !confirms
    readonly property bool held: byPasscode && waits > 0
    // How far the dots have become the field.
    property real opening: byPasscode ? 0 : 1

    readonly property string trouble: different ? qsTr("The two passwords are not the same.") : problem
    readonly property int wide: Math.min(width - 2 * Theme.space.md, 420)
    // The room there is above Cancel, and what of it cannot be left out.
    readonly property real room: height - cancelButton.height - 2 * Theme.space.xs
    readonly property real passcodeRoom: room - titleLabel.height - Theme.space.md - (box.visible ? box.height + Theme.space.xs : 0)
    readonly property real least: titleLabel.height + Theme.space.md + answers.height
                                  + (trouble !== "" && !byPasscode ? Theme.space.xs + troubleLabel.height : 0)
    readonly property real messageAdds: messageLabel.height + Theme.space.xxs
    readonly property bool showsMessage: message !== "" && least + messageAdds <= room
    // The wait has one of its own.
    readonly property bool showsLock: !held && least + (message !== "" ? messageAdds : 0) + lock.height + Theme.space.sm <= room
    property real shakeOffset: 0

    signal answered(string text, bool ticked, bool passcode)
    signal cancelled

    // Empty, with the keyboard in the field: as it opens.
    function reset() {
        different = false;
        field.clear();
        again.clear();
        pane.clear();
        pane.errorText = "";
        takeKeyboard();
    }

    function takeKeyboard() {
        (confirms ? goOn : held ? waitPane : byPasscode ? pane : field).forceActiveFocus();
    }

    function usePassword(yes: bool) {
        if (checking)
            return;
        prefersPassword = yes;
        problem = "";
        reset();
    }

    // It was wrong.
    function shake() {
        reset();
        pane.errorText = problem;
        if (byPasscode)
            pane.shake();
        else if (!Theme.reduceMotion)
            shaking.restart();
    }

    function submit() {
        if (checking)
            return;
        if (confirms) {
            answered("", ticked, false);
            return;
        }
        if (byPasscode) {
            // The dots stay full while it is checked.
            answered(pane.text, ticked, true);
            return;
        }
        if (field.text === "") {
            field.forceActiveFocus();
            return;
        }
        if (isNew && again.text !== field.text) {
            // Typed once so far, or not the same.
            if (again.text !== "") {
                different = true;
                again.clear();
            }
            again.forceActiveFocus();
            return;
        }
        const text = field.text;
        field.clear();
        again.clear();
        answered(text, ticked, false);
    }

    function cancel() {
        field.clear();
        again.clear();
        pane.clear();
        cancelled();
    }

    onHeldChanged: {
        if (!held)
            pane.errorText = "";
        takeKeyboard();
    }

    Accessible.role: Accessible.Dialog
    Accessible.name: title

    Keys.onEscapePressed: cancel()

    Behavior on opening {
        enabled: !Theme.reduceMotion && panel.takesPasscode && panel.visible
        NumberAnimation {
            duration: Theme.motion.medium
            easing.type: Theme.motion.easeOut
        }
    }

    SequentialAnimation {
        id: shaking

        NumberAnimation { target: panel; property: "shakeOffset"; to: -12; duration: 50 }
        NumberAnimation { target: panel; property: "shakeOffset"; to: 12; duration: 80 }
        NumberAnimation { target: panel; property: "shakeOffset"; to: -8; duration: 70 }
        NumberAnimation { target: panel; property: "shakeOffset"; to: 6; duration: 60 }
        NumberAnimation { target: panel; property: "shakeOffset"; to: 0; duration: 50 }
    }

    Column {
        id: column

        anchors.horizontalCenter: parent.horizontalCenter
        // A little above the middle, where the eye looks first.
        y: Math.max(Theme.space.xs, Math.round((panel.room - height) * 0.42))
        width: panel.wide

        Item {
            id: lock
            objectName: "keyringLock"

            width: parent.width
            height: 40
            visible: panel.showsLock

            Glyph {
                anchors.centerIn: parent
                name: "lock"
                size: 40
                weight: 2.2
                color: Theme.color.label
            }
        }
        Item {
            width: 1
            height: Theme.space.sm
            visible: lock.visible
        }
        Label {
            id: titleLabel
            objectName: "keyringTitle"

            width: parent.width
            textStyle: Theme.type.title3
            emphasized: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
            // What a program says is text, whatever it looks like.
            textFormat: Text.PlainText
            text: panel.title
        }
        Item {
            width: 1
            height: Theme.space.xxs
            visible: messageLabel.visible
        }
        Label {
            id: messageLabel
            objectName: "keyringMessage"

            width: parent.width
            visible: panel.showsMessage
            textStyle: Theme.type.subheadline
            color: Theme.color.secondaryLabel
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: 4
            elide: Text.ElideRight
            textFormat: Text.PlainText
            text: panel.message
        }
        Item {
            width: 1
            height: Theme.space.md
        }

        Column {
            id: answers

            x: Math.round((parent.width - width) / 2) + panel.shakeOffset
            width: Math.min(parent.width, 300)
            spacing: Theme.space.xs

            PasscodePane {
                id: pane
                objectName: "keyringPasscode"

                anchors.horizontalCenter: parent.horizontalCenter
                visible: panel.byPasscode && !panel.held
                active: panel.byPasscode && !panel.held
                busy: panel.checking
                // With its smallest buttons it is this tall.
                padShown: panel.padShown && panel.passcodeRoom >= 302
                room: panel.passcodeRoom
                onSubmitted: panel.submit()
                onUsePassword: panel.usePassword(true)
                // Otherwise it would only empty itself.
                Keys.onEscapePressed: panel.cancel()
            }
            WaitPane {
                id: waitPane
                objectName: "keyringWait"

                width: parent.width
                visible: panel.held
                room: panel.passcodeRoom
                remaining: panel.byPasscode ? panel.waits : 0
                takes: panel.waitTakes
                other: qsTr("Use Password")
                onUseOther: panel.usePassword(true)
            }
            PasswordField {
                id: field
                objectName: "keyringField"

                width: parent.width
                visible: !panel.confirms && !panel.byPasscode
                focus: true
                opening: panel.opening
                busy: panel.checking
                placeholderText: panel.isNew ? qsTr("New Password") : qsTr("Password")
                submitText: panel.continueText || qsTr("Unlock")
                onSubmitted: panel.submit()
            }
            PasswordField {
                id: again
                objectName: "keyringAgain"

                width: parent.width
                visible: panel.isNew && !panel.confirms
                busy: panel.checking
                placeholderText: qsTr("Once More")
                submitText: panel.continueText || qsTr("Continue")
                onSubmitted: panel.submit()
            }

            LinkButton {
                objectName: "keyringUsePasscode"

                anchors.horizontalCenter: parent.horizontalCenter
                // Above an on-screen keyboard there may be no room for it.
                visible: panel.takesPasscode && panel.prefersPassword && !panel.isNew && !panel.confirms
                         && panel.passcodeRoom >= field.height + Theme.space.xs + height
                text: qsTr("Use Passcode")
                onClicked: panel.usePassword(false)
            }

            T.AbstractButton {
                id: goOn
                objectName: "keyringGoOn"

                width: parent.width
                height: Theme.space.touchTarget
                visible: panel.confirms
                enabled: !panel.checking
                opacity: enabled ? 1 : 0.6
                text: panel.continueText || qsTr("Continue")
                Accessible.name: text
                Keys.onReturnPressed: click()
                Keys.onEnterPressed: click()
                onClicked: panel.submit()

                background: Rectangle {
                    radius: height / 2
                    color: goOn.pressed ? Qt.darker(Theme.color.accent, 1.2) : Theme.color.accent
                    border.width: goOn.visualFocus ? 3 : 0
                    border.color: Theme.color.label
                }
                contentItem: Label {
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    textStyle: Theme.type.body
                    emphasized: true
                    color: Theme.color.accentLabel
                    text: goOn.text
                }
            }

            Item {
                id: box
                objectName: "keyringChoice"

                width: parent.width
                height: Math.max(Theme.space.touchTarget, boxLabel.height)
                visible: panel.choice !== ""

                Label {
                    id: boxLabel

                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - toggle.width - Theme.space.sm
                    textStyle: Theme.type.footnote
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    text: panel.choice
                }
                Toggle {
                    id: toggle
                    objectName: "keyringToggle"

                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    enabled: !panel.checking
                    // The keyboard stays in the field after a press.
                    focusPolicy: Qt.TabFocus
                    Accessible.name: panel.choice
                    onToggled: panel.ticked = checked

                    // A press ends a plain binding.
                    Binding on checked {
                        value: panel.ticked
                    }
                }
            }
        }

        Item {
            width: 1
            height: Theme.space.xs
            visible: troubleLabel.visible
        }
        Label {
            id: troubleLabel
            objectName: "keyringProblem"

            width: parent.width
            // The dots have their own line for it.
            visible: panel.trouble !== "" && !panel.byPasscode
            textStyle: Theme.type.footnote
            color: Theme.color.danger
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: 3
            elide: Text.ElideRight
            textFormat: Text.PlainText
            text: panel.trouble
        }
    }

    LinkButton {
        id: cancelButton
        objectName: "keyringCancel"

        anchors.horizontalCenter: parent.horizontalCenter
        // At the bottom, where a thumb is; on a large screen not far below the
        // rest.
        y: Math.min(panel.room + Theme.space.xs, panel.height < 700 ? panel.height : column.y + column.height + 96)
        text: panel.cancelText || qsTr("Cancel")
        onClicked: panel.cancel()
    }
}
