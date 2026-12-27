// The password prompt's box with the mouse and the keyboard: what it says,
// typing a password and Enter or Allow, nothing to allow without one, Cancel
// and Escape at any time, a wrong password cleared for the next, another
// administrator chosen from the list, a question that is not the password,
// and what it leaves out when there is little room.
import QtQuick
import QtTest
import MFruit
import "../.."

Item {
    id: root

    width: 640
    height: 600

    PasswordPanel {
        id: panel

        anchors.centerIn: parent
        room: root.height
        message: "A password is needed to change the time zone."
        people: [{ name: "alex", realName: "Alex Rivera", initials: "AR" }]
    }

    SignalSpy {
        id: answered

        target: panel
        signalName: "answered"
    }
    SignalSpy {
        id: cancelled

        target: panel
        signalName: "cancelled"
    }
    SignalSpy {
        id: chosen

        target: panel
        signalName: "personChosen"
    }

    TestCase {
        name: "Password"
        when: windowShown

        readonly property var three: [{ name: "alex", realName: "Alex Rivera", initials: "AR" },
                                      { name: "sam", realName: "Sam Okafor", initials: "SO" },
                                      { name: "kim", realName: "Kim", initials: "K" }]

        function init() {
            Theme.reduceMotion = false;
            panel.room = root.height;
            panel.people = [three[0]];
            panel.person = 0;
            panel.question = "";
            panel.answerVisible = false;
            panel.checking = false;
            panel.problem = "";
            panel.reset();
            answered.clear();
            cancelled.clear();
            chosen.clear();
        }

        function find(name) {
            const item = findChild(panel, name);
            verify(item, name);
            return item;
        }
        function type(text) {
            for (const letter of text)
                keyClick(letter);
        }

        function test_what_it_says() {
            compare(find("title").text, "Administrator Password");
            compare(find("message").text, "A password is needed to change the time zone.");
            compare(find("personName").text, "Alex Rivera");
            compare(find("placeholder").text, "Password");
            verify(find("lock").visible);
            verify(!find("problem").visible);
            verify(!find("personArrow").visible);
        }

        function test_enter_answers() {
            const field = find("field");
            verify(field.activeFocus);
            type("secret");
            compare(field.text, "secret");
            compare(field.echoMode, TextInput.Password);
            keyClick(Qt.Key_Return);
            compare(answered.count, 1);
            compare(answered.signalArguments[0][0], "secret");
            // It is not kept.
            compare(field.text, "");
        }

        function test_allow_answers() {
            type("secret");
            mouseClick(find("allow"));
            compare(answered.count, 1);
            compare(answered.signalArguments[0][0], "secret");
        }

        function test_nothing_typed() {
            verify(!find("allow").enabled);
            mouseClick(find("allow"));
            keyClick(Qt.Key_Return);
            compare(answered.count, 0);
            type("s");
            verify(find("allow").enabled);
        }

        function test_cancel() {
            type("secret");
            mouseClick(find("cancel"));
            compare(cancelled.count, 1);
            compare(find("field").text, "");
            keyClick(Qt.Key_Escape);
            compare(cancelled.count, 2);
            compare(answered.count, 0);
        }

        function test_checking() {
            type("secret");
            keyClick(Qt.Key_Return);
            panel.checking = true;
            verify(find("busy").visible);
            verify(!find("allow").visible);
            // Nothing more can be typed, but the keyboard stays here: Escape
            // and Cancel still put it away.
            type("more");
            compare(find("field").text, "");
            keyClick(Qt.Key_Return);
            compare(answered.count, 1);
            keyClick(Qt.Key_Escape);
            compare(cancelled.count, 1);
            mouseClick(find("cancel"));
            compare(cancelled.count, 2);
        }

        function test_wrong_password() {
            type("wrong");
            keyClick(Qt.Key_Return);
            panel.checking = true;
            panel.checking = false;
            panel.problem = "That password did not work. Try again.";
            panel.shake();
            verify(find("problem").visible);
            compare(find("problem").text, "That password did not work. Try again.");
            // Straight on with the next.
            type("right");
            keyClick(Qt.Key_Enter);
            compare(answered.count, 2);
            compare(answered.signalArguments[1][0], "right");
            // It comes to rest where it was.
            tryCompare(find("entry"), "x", 0);
        }

        function test_reduce_motion_does_not_shake() {
            Theme.reduceMotion = true;
            panel.shake();
            wait(60);
            compare(find("entry").x, 0);
        }

        function test_another_person_with_the_mouse() {
            panel.people = three;
            verify(find("personArrow").visible);
            type("sec");
            mouseClick(find("personRow"));
            tryVerify(() => find("list").visible);
            compare(find("choice-1").text, "Sam Okafor");
            mouseClick(find("choice-1"));
            compare(chosen.count, 1);
            compare(chosen.signalArguments[0][0], 1);
            verify(!find("list").visible);
            // What was typed was for the other one.
            compare(find("field").text, "");
            verify(find("field").activeFocus);
            panel.person = 1;
            compare(find("personName").text, "Sam Okafor");
        }

        function test_another_person_with_the_keyboard() {
            panel.people = three;
            keyClick(Qt.Key_Tab, Qt.ShiftModifier);
            verify(find("personRow").activeFocus);
            keyClick(Qt.Key_Space);
            tryVerify(() => find("list").visible);
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Up);
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Return);
            compare(chosen.count, 1);
            compare(chosen.signalArguments[0][0], 2);
            verify(!find("list").visible);
            verify(find("field").activeFocus);
            compare(answered.count, 0);
        }

        function test_escape_closes_the_list_first() {
            panel.people = three;
            mouseClick(find("personRow"));
            tryVerify(() => find("list").visible);
            keyClick(Qt.Key_Escape);
            verify(!find("list").visible);
            compare(cancelled.count, 0);
            verify(find("field").activeFocus);
            keyClick(Qt.Key_Escape);
            compare(cancelled.count, 1);
        }

        function test_one_person_has_no_list() {
            mouseClick(find("personRow"));
            verify(!find("list").visible);
            verify(find("field").activeFocus);
        }

        function test_no_other_person_while_checking() {
            panel.people = three;
            panel.checking = true;
            mouseClick(find("personRow"));
            verify(!find("list").visible);
        }

        function test_another_question() {
            panel.question = "Verification code";
            panel.answerVisible = true;
            compare(find("placeholder").text, "Verification code");
            compare(find("field").echoMode, TextInput.Normal);
        }

        function test_the_on_screen_keyboard_knows_it_is_secret() {
            const hints = find("field").inputMethodHints;
            verify(hints & Qt.ImhSensitiveData);
            verify(hints & Qt.ImhNoPredictiveText);
        }

        function test_little_room() {
            waitForRendering(panel);
            const whole = panel.height;
            verify(whole > 250 && whole <= 360, whole);
            // Above an on-screen keyboard: without the lock.
            panel.room = whole - 1;
            verify(!find("lock").visible);
            verify(find("personRow").visible);
            // A column takes its new height with the next picture.
            tryVerify(() => panel.height <= panel.room);
            const smaller = panel.height;
            verify(smaller < whole - 52, smaller);
            panel.room = smaller - 1;
            verify(!find("personRow").visible);
            tryVerify(() => panel.height <= panel.room);
            // With several, it must be seen whose password it is.
            panel.people = three;
            verify(find("personRow").visible);
            // All of it back with the room.
            panel.room = root.height;
            verify(find("lock").visible);
            tryCompare(panel, "height", whole);
        }

        function test_long_message_and_name() {
            panel.message = "Authentication is needed to run “/usr/bin/a-program-with-a-very-long-name-indeed --with options” as the super user.";
            panel.people = [{ name: "x", realName: "Wilhelmina Featherstonehaugh-Cholmondeley", initials: "WF" }];
            verify(find("message").lineCount > 1);
            verify(find("message").width <= panel.width);
            verify(find("personName").truncated);
            compare(panel.width, 340);
            panel.message = "A password is needed to change the time zone.";
        }
    }
}
