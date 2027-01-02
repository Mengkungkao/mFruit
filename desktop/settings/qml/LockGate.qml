// In the place of a page's settings, until the person has said who they are:
// with their passcode, or with their password in the desktop's own prompt.
//
//     LockGate { passcode: passcode; visible: page.shut }
//     PasscodeSettings { id: passcode; onConfirmed: ...; onRejected: gate.reject() }
//
// A wrong passcode counts as at the lock screen, and waits as there (TryWait).
import QtQuick
import MFruit

FocusScope {
    id: gate

    required property PasscodeSettings passcode
    // The height there is for all of it.
    property real room: 1000

    readonly property bool held: waits.passcode > 0
    readonly property bool typing: passcode.usable && !held
    readonly property bool roomy: room >= 480

    function reject() {
        waits.look();
        if (!typing)
            return;
        pane.errorText = "Wrong passcode. Try again.";
        pane.shake();
    }

    implicitHeight: column.height + 2 * column.y
    onVisibleChanged: pane.clear()

    TryWait {
        id: waits

        folder: gate.passcode.files
    }

    Keyboards {
        id: keyboards
    }

    Column {
        id: column

        y: gate.roomy ? Theme.space.lg : 0
        width: parent.width
        spacing: Theme.space.md

        Glyph {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: gate.roomy && !gate.held
            name: "lock"
            size: 32
            color: Theme.color.secondaryLabel
        }

        Column {
            width: parent.width
            spacing: Theme.space.xxs
            visible: !gate.held

            Label {
                objectName: "gateTitle"

                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                // The pane says it, where there is little height.
                visible: gate.roomy || !gate.typing
                textStyle: Theme.type.headline
                wrapMode: Text.Wrap
                text: gate.passcode.usable ? "Enter Your Passcode" : "These Settings Are Locked"
            }
            Label {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                visible: gate.roomy || !gate.passcode.usable
                textStyle: Theme.type.subheadline
                color: Theme.color.secondaryLabel
                wrapMode: Text.Wrap
                text: "Only you can change how this desktop is locked."
            }
        }

        PasscodePane {
            id: pane
            objectName: "gatePane"

            anchors.horizontalCenter: parent.horizontalCenter
            visible: gate.typing
            active: gate.typing
            focus: gate.typing
            busy: gate.passcode.busy
            padShown: keyboards.touchScreen || !keyboards.connected
            room: gate.room - y
            hint: !gate.roomy ? "Enter your passcode" : padShown ? "" : "Type your passcode"
            onSubmitted: {
                const code = text;
                clear();
                gate.passcode.check(code);
            }
            onUsePassword: gate.passcode.confirm()
        }

        WaitPane {
            objectName: "gateWait"

            anchors.horizontalCenter: parent.horizontalCenter
            focus: gate.held
            room: gate.room
            remaining: gate.passcode.usable ? waits.passcode : 0
            takes: waits.passcodeTakes
            other: "Use Password"
            onUseOther: gate.passcode.confirm()
        }

        GroupedList {
            width: parent.width
            visible: !gate.passcode.usable

            ListRow {
                id: row
                objectName: "gatePassword"

                text: "Enter Password"
                accessory: ListRow.Chevron
                enabled: !gate.passcode.busy
                focus: true
                onClicked: gate.passcode.confirm()
                Keys.onReturnPressed: gate.passcode.confirm()
                Keys.onEnterPressed: gate.passcode.confirm()
            }
        }
    }
}
