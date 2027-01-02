// Lock Screen: when the screen turns off by itself, and how long after that
// the desktop asks for the password; and the passcode, which opens the login
// screen, the lock screen and the saved passwords too (PasscodeSettings).
//
// Who has a password types it, or their passcode, each time before any of it
// shows (LockGate): otherwise whoever finds the desktop open could keep it from
// ever locking.
//
// The times are kept in GNOME's settings (RestChoices, LockChoices), and the shell
// follows them (Rest and Locker, desktop/shell).
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

DetailPage {
    id: page

    required property RestChoices rest
    required property LockChoices lock
    readonly property var times: [60, 120, 300, 600, 1800, 3600, 0]
    readonly property var delays: [0, 60, 300, 900, -1]

    readonly property alias passcode: passcode
    // They said who they are, since the page opened.
    property bool opened: false

    shut: lock.hasPassword && !opened

    PasscodeSettings {
        id: passcode

        onConfirmed: {
            page.opened = true;
            offRow.forceActiveFocus();
        }
        onRejected: gate.reject()
        onFailed: message => {
            passcodeAlert.message = message;
            passcodeAlert.open();
        }
    }

    // The person may have been given a password since.
    Component.onCompleted: lock.refresh()

    // "10 minutes", whichever time another program may have chosen.
    function inWords(seconds: int): string {
        if (seconds === 0)
            return "Never";
        const [count, unit] = seconds % 3600 === 0 ? [seconds / 3600, "hour"]
                              : seconds % 60 === 0 ? [seconds / 60, "minute"] : [seconds, "second"];
        return count + " " + unit + (count === 1 ? "" : "s");
    }

    // How long after the screen turned off.
    function delayInWords(seconds: int): string {
        return seconds < 0 ? "Never" : seconds === 0 ? "At Once" : "After " + inWords(seconds);
    }

    function delayChoices(): var {
        const now = lock.seconds;
        const all = delays.includes(now) ? delays
                    : [...delays, now].sort((a, b) => (a < 0 ? Infinity : a) - (b < 0 ? Infinity : b));
        return all.map(seconds => ({ value: String(seconds), text: delayInWords(seconds), detail: "",
                                     current: seconds === now }));
    }

    // The times to choose from, with the one in use among them.
    function choices(): var {
        const now = rest.seconds;
        const all = times.includes(now) ? times
                    : [...times, now].sort((a, b) => (a || Infinity) - (b || Infinity));
        return all.map(seconds => ({ value: String(seconds), text: inWords(seconds), detail: "",
                                     current: seconds === now }));
    }

    LockGate {
        id: gate
        objectName: "lockGate"

        width: parent.width
        room: page.flickable.height - y - 2 * Theme.space.lg
        visible: page.shut
        passcode: page.passcode
        // The keyboard starts here.
        focus: page.shut
    }

    GroupedList {
        width: parent.width
        visible: !page.shut
        footer: !page.rest.available
                ? "The desktop\u2019s settings are not installed, so this page cannot change anything."
                : page.rest.seconds === 0
                ? "The screen stays on. Rest in Control Centre turns it off; any key, the mouse or a touch brings it back."
                : "After this long without the mouse, the keyboard or a touch. Any of them brings it back. The "
                  + "Raspberry Pi stays on: downloads and music go on, and a video keeps the screen on."

        ListRow {
            id: offRow
            objectName: "item-screen-off"

            function open() {
                timeSheet.show(text, page.choices());
            }

            text: "Turn Off the Screen"
            value: page.rest.available ? page.inWords(page.rest.seconds) : ""
            accessory: enabled ? ListRow.Chevron : ListRow.None
            enabled: page.rest.available
            focus: !page.shut
            onClicked: open()
            Keys.onReturnPressed: open()
            Keys.onEnterPressed: open()
        }
    }

    GroupedList {
        width: parent.width
        visible: !page.shut
        footer: !page.lock.available ? ""
                : !page.lock.hasPassword
                ? "You have no password, so the desktop is never locked: nobody could unlock it."
                : page.lock.seconds < 0
                ? "Whoever moves the mouse has the desktop. Super and L, or Lock in Control Centre, still lock it."
                : "Counted from when the screen turned off, by itself or with Rest in Control Centre."

        ListRow {
            id: askRow
            objectName: "item-ask-password"

            function open() {
                delaySheet.show(text, page.delayChoices());
            }

            text: "Ask for the Password"
            value: page.lock.available ? page.delayInWords(page.lock.seconds) : ""
            accessory: enabled ? ListRow.Chevron : ListRow.None
            enabled: page.lock.available && page.lock.hasPassword
            onClicked: open()
            Keys.onReturnPressed: open()
            Keys.onEnterPressed: open()
        }
        InfoRow {
            objectName: "item-lock-now"

            text: "Lock Now"
            value: "Super and L"
        }
    }

    GroupedList {
        width: parent.width
        visible: page.lock.hasPassword && !page.shut
        footer: (passcode.on && !passcode.opensSaved
                 ? "Six digits that open the login screen and the lock screen, but not your saved passwords yet: "
                   + "Change Passcode does that. "
                 : "Six digits that open the login screen, the lock screen and your saved passwords. ")
                + "Your password opens them too, and is still needed to install software, and after ten wrong "
                + "passcodes. After four wrong ones in a row the next one has to wait."

        ListRow {
            id: passcodeRow
            objectName: "item-passcode"

            text: passcode.on ? "Change Passcode" : "Turn On Passcode"
            accessory: ListRow.Chevron
            enabled: !passcode.busy
            onClicked: passcodeSheet.show()
            Keys.onReturnPressed: passcodeSheet.show()
            Keys.onEnterPressed: passcodeSheet.show()
        }
        ListRow {
            objectName: "passcodeOff"

            text: "Turn Off Passcode"
            visible: passcode.on
            enabled: !passcode.busy
            onClicked: passcodeSheet.showRemoval()
            Keys.onReturnPressed: passcodeSheet.showRemoval()
            Keys.onEnterPressed: passcodeSheet.showRemoval()
        }
    }

    overlay: [
        PasscodeSheet {
            id: passcodeSheet
            objectName: "passcodeSheet"

            passcode: page.passcode
            // Turn Off goes, when it is done.
            onDone: passcodeRow.forceActiveFocus()
            onRejected: passcodeRow.forceActiveFocus()
        },
        Alert {
            id: passcodeAlert
            objectName: "passcodeAlert"

            title: page.shut ? "The settings stay locked" : "The passcode was not changed"
            buttons: [{ text: "OK", role: "default" }]
            onClicked: (page.shut ? gate : passcodeRow).forceActiveFocus()
        },
        ChoiceSheet {
            id: delaySheet
            objectName: "delaySheet"

            onChosen: value => {
                askRow.forceActiveFocus();
                page.lock.seconds = Number(value);
            }
            onRejected: askRow.forceActiveFocus()
        },
        ChoiceSheet {
            id: timeSheet
            objectName: "timeSheet"

            onChosen: value => {
                offRow.forceActiveFocus();
                page.rest.seconds = Number(value);
            }
            onRejected: offRow.forceActiveFocus()
        }
    ]
}
