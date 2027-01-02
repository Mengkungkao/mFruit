// What opens the saved passwords: what it says, a password with Enter or the
// round button, nothing without one, Cancel and Escape at any time, a wrong
// password cleared for the next, a new password typed twice, a plain yes or
// no, a box to tick, the passcode in place of the password and back, its
// waits, and that it fits every screen with and without the on-screen
// keyboard.
import QtQuick
import QtTest
import MFruit
import "../.."

Item {
    id: root

    width: 1920
    height: 1080

    KeyringPanel {
        id: panel

        width: 480
        height: 608
    }

    SignalSpy { id: answered; target: panel; signalName: "answered" }
    SignalSpy { id: cancelled; target: panel; signalName: "cancelled" }

    TestCase {
        name: "KeyringPanel"
        when: windowShown

        function init() {
            panel.width = 480;
            panel.height = 608;
            panel.title = "Unlock Saved Passwords";
            panel.message = "An app wants to use the passwords saved on this computer.";
            panel.isNew = panel.confirms = panel.checking = panel.ticked = false;
            panel.choice = panel.problem = panel.continueText = panel.cancelText = "";
            panel.takesPasscode = panel.prefersPassword = false;
            panel.padShown = true;
            panel.waits = panel.waitTakes = 0;
            panel.reset();
            answered.clear();
            cancelled.clear();
        }

        function find(name: string): Item {
            const item = findChild(panel, name);
            verify(item, name);
            return item;
        }
        function type(text: string) {
            for (const letter of text)
                keyClick(letter);
        }

        function test_what_it_says() {
            compare(find("keyringTitle").text, "Unlock Saved Passwords");
            verify(find("keyringMessage").visible);
            verify(find("keyringLock").visible);
            verify(find("keyringField").activeFocus);
            compare(find("keyringField").echoMode, TextInput.Password);
            verify(!find("keyringAgain").visible);
            verify(!find("keyringGoOn").visible);
            verify(!find("keyringChoice").visible);
            verify(!find("keyringProblem").visible);
            verify(!find("keyringPasscode").visible);
            verify(!find("keyringUsePasscode").visible);
        }

        function withPasscode() {
            panel.takesPasscode = true;
            panel.reset();
        }

        function test_the_passcode() {
            withPasscode();
            const pane = find("keyringPasscode");
            verify(pane.visible && pane.activeFocus);
            verify(!find("keyringField").visible);
            verify(findChild(pane, "passcodePad").visible);
            for (const digit of "1234")
                mouseClick(findChild(pane, "passcode " + digit));
            type("5");
            compare(answered.count, 0);
            type("6");
            compare(answered.count, 1);
            compare(answered.signalArguments[0][0], "123456");
            compare(answered.signalArguments[0][2], true);
            // Nothing counts while it is checked, and Cancel does.
            panel.checking = true;
            type("7");
            compare(pane.text, "123456");
            mouseClick(findChild(pane, "usePassword"));
            verify(pane.visible && !panel.prefersPassword);
            // It was wrong.
            panel.checking = false;
            panel.problem = "Wrong passcode. Try again.";
            panel.shake();
            compare(pane.text, "");
            compare(findChild(pane, "passcodeMessage").text, "Wrong passcode. Try again.");
            verify(!find("keyringProblem").visible);
            verify(pane.activeFocus);
            type("12");
            keyClick(Qt.Key_Escape);
            compare(cancelled.count, 1);
            compare(pane.text, "");
        }

        function test_the_password_and_back() {
            withPasscode();
            panel.problem = "Wrong passcode. Try again.";
            mouseClick(findChild(find("keyringPasscode"), "usePassword"));
            const field = find("keyringField");
            verify(field.visible && field.activeFocus);
            verify(!find("keyringPasscode").visible && !find("keyringProblem").visible);
            tryCompare(field, "opening", 1);
            type("abc");
            keyClick(Qt.Key_Return);
            compare(answered.signalArguments[0][0], "abc");
            compare(answered.signalArguments[0][2], false);
            // A wrong one stays with the password.
            panel.problem = "Wrong password. Try again.";
            panel.shake();
            verify(field.activeFocus && find("keyringProblem").visible);
            tryCompare(panel, "shakeOffset", 0);
            mouseClick(find("keyringUsePasscode"));
            verify(find("keyringPasscode").activeFocus && !field.visible);
            compare(findChild(find("keyringPasscode"), "passcodeMessage").text, "");
        }

        // The passcode was wrong too often.
        function test_only_the_password_now() {
            withPasscode();
            type("123456");
            panel.takesPasscode = false;
            panel.problem = "Wrong too often. Enter your password.";
            panel.shake();
            verify(find("keyringField").activeFocus);
            compare(find("keyringProblem").text, "Wrong too often. Enter your password.");
            verify(!find("keyringUsePasscode").visible);
            tryCompare(panel, "shakeOffset", 0);
        }

        function test_waits() {
            withPasscode();
            panel.waitTakes = 300;
            panel.waits = 290;
            const wait = find("keyringWait");
            verify(wait.visible && !find("keyringPasscode").visible);
            verify(!find("keyringLock").visible);
            compare(findChild(wait, "waitText").text, "Try again in 5 minutes");
            type("123456");
            compare(answered.count, 0);
            mouseClick(findChild(wait, "waitOther"));
            verify(find("keyringField").activeFocus && !wait.visible);
            panel.usePassword(false);
            verify(wait.visible);
            // It is over.
            panel.waits = 0;
            verify(!wait.visible && find("keyringPasscode").activeFocus);
        }

        function test_answers() {
            keyClick(Qt.Key_Return);
            compare(answered.count, 0);
            type("abc 1");
            keyClick(Qt.Key_Return);
            compare(answered.count, 1);
            compare(answered.signalArguments[0][0], "abc 1");
            compare(answered.signalArguments[0][1], false);
            // Nothing of it is left.
            compare(find("keyringField").text, "");
            type("x");
            mouseClick(findChild(find("keyringField"), "submitButton"));
            compare(answered.count, 2);
        }

        function test_checking() {
            type("abc");
            panel.checking = true;
            keyClick(Qt.Key_Return);
            compare(answered.count, 0);
            keyClick(Qt.Key_Escape);
            compare(cancelled.count, 1);
        }

        function test_wrong() {
            type("abc");
            panel.problem = "The unlock password was incorrect";
            panel.shake();
            verify(find("keyringProblem").visible);
            compare(find("keyringField").text, "");
            verify(find("keyringField").activeFocus);
            tryCompare(panel, "shakeOffset", 0);
        }

        function test_cancel() {
            type("abc");
            mouseClick(find("keyringCancel"));
            compare(cancelled.count, 1);
            compare(find("keyringField").text, "");
            keyClick(Qt.Key_Escape);
            compare(cancelled.count, 2);
        }

        function test_new_password() {
            panel.isNew = true;
            panel.reset();
            verify(find("keyringAgain").visible);
            type("one");
            keyClick(Qt.Key_Return);
            compare(answered.count, 0);
            verify(find("keyringAgain").activeFocus);
            type("two");
            keyClick(Qt.Key_Return);
            compare(answered.count, 0);
            compare(find("keyringProblem").text, "The two passwords are not the same.");
            compare(find("keyringAgain").text, "");
            type("one");
            keyClick(Qt.Key_Return);
            compare(answered.count, 1);
            compare(answered.signalArguments[0][0], "one");
        }

        function test_yes_or_no() {
            panel.confirms = true;
            panel.continueText = "Store";
            panel.reset();
            verify(!find("keyringField").visible);
            compare(find("keyringGoOn").text, "Store");
            keyClick(Qt.Key_Return);
            compare(answered.count, 1);
            mouseClick(find("keyringGoOn"));
            compare(answered.count, 2);
        }

        function test_box() {
            panel.choice = "Automatically unlock this keyring whenever I'm logged in";
            verify(find("keyringChoice").visible);
            mouseClick(find("keyringToggle"));
            verify(panel.ticked);
            type("a");
            keyClick(Qt.Key_Return);
            compare(answered.signalArguments[0][1], true);
            // The next one comes as its program wants it.
            panel.ticked = false;
            compare(find("keyringToggle").checked, false);
        }

        // How tall the letters are differs with the fonts installed: what is
        // left out is looked at where there is clearly room, or none.
        function test_it_fits_data() {
            return [{ tag: "HAT upright", w: 480, h: 608, lock: true, message: true },
                    { tag: "HAT upright, keyboard", w: 480, h: 330, lock: true, message: true },
                    { tag: "HAT lying", w: 640, h: 448, lock: true, message: true },
                    { tag: "HAT lying, keyboard", w: 640, h: 220 },
                    { tag: "HAT lying at 150%, keyboard", w: 427, h: 165 },
                    { tag: "no room for the lock", w: 640, h: 190, lock: false, message: true },
                    { tag: "nor for the message", w: 640, h: 155, lock: false, message: false },
                    { tag: "monitor", w: 1920, h: 1048, lock: true, message: true },
                    { tag: "passcode, HAT upright", w: 480, h: 608, pad: true },
                    { tag: "passcode, HAT upright, keyboard", w: 480, h: 330, pad: false },
                    { tag: "passcode, HAT lying", w: 640, h: 448, pad: true },
                    { tag: "passcode, HAT lying, keyboard", w: 640, h: 220, pad: false },
                    { tag: "passcode, HAT lying at 150%", w: 427, h: 293, pad: false },
                    { tag: "passcode, monitor", w: 1920, h: 1048, pad: true, lock: true, message: true }];
        }
        function test_it_fits(data) {
            panel.width = data.w;
            panel.height = data.h;
            if (data.pad !== undefined)
                withPasscode();
            waitForRendering(panel);
            if (data.lock !== undefined) {
                compare(find("keyringLock").visible, data.lock);
                compare(find("keyringMessage").visible, data.message);
            }
            // The lock goes first.
            verify(find("keyringMessage").visible || !find("keyringLock").visible);
            const cancel = find("keyringCancel");
            const title = find("keyringTitle");
            if (data.pad !== undefined) {
                const pane = find("keyringPasscode");
                compare(pane.padShown, data.pad);
                verify(pane.mapToItem(panel, 0, pane.height).y <= cancel.y, pane.height + " above " + cancel.y);
                if (data.pad)
                    verify(findChild(pane, "passcode 1").width >= 44);
                mouseClick(findChild(pane, "usePassword"));
                tryCompare(find("keyringField"), "opening", 1);
                const other = find("keyringUsePasscode");
                if (other.visible)
                    verify(other.mapToItem(panel, 0, other.height).y <= cancel.y);
            }
            const field = find("keyringField");
            verify(title.mapToItem(panel, 0, 0).y >= 0);
            verify(field.mapToItem(panel, 0, field.height).y <= cancel.y);
            verify(cancel.y + cancel.height <= panel.height);
            verify(field.mapToItem(panel, 0, 0).x >= 0);
            verify(title.mapToItem(panel, title.width, 0).x <= panel.width);
        }
    }
}
