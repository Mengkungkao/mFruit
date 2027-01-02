// What opens the saved passwords: what it says, a password with Enter or the
// round button, nothing without one, Cancel and Escape at any time, a wrong
// password cleared for the next, a new password typed twice, a plain yes or
// no, a box to tick, and that it fits every screen with and without the
// on-screen keyboard.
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
                    { tag: "monitor", w: 1920, h: 1048, lock: true, message: true }];
        }
        function test_it_fits(data) {
            panel.width = data.w;
            panel.height = data.h;
            waitForRendering(panel);
            if (data.lock !== undefined) {
                compare(find("keyringLock").visible, data.lock);
                compare(find("keyringMessage").visible, data.message);
            }
            // The lock goes first.
            verify(find("keyringMessage").visible || !find("keyringLock").visible);
            const cancel = find("keyringCancel");
            const field = find("keyringField");
            const title = find("keyringTitle");
            verify(title.mapToItem(panel, 0, 0).y >= 0);
            verify(field.mapToItem(panel, 0, field.height).y <= cancel.y);
            verify(cancel.y + cancel.height <= panel.height);
            verify(field.mapToItem(panel, 0, 0).x >= 0);
            verify(title.mapToItem(panel, title.width, 0).x <= panel.width);
        }
    }
}
