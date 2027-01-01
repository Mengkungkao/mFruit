import QtQuick
import QtTest
import MFruit
import MFruit.Lock

TestCase {
    id: tests

    name: "LockScreen"
    when: windowShown
    visible: true
    width: 1280
    height: 800

    Component {
        id: component

        LockScreen {
            anchors.fill: parent
            focus: true
            realName: "Alice Liddell"
            initials: "AL"
        }
    }

    property LockScreen screen
    property PasswordCheck check
    property SignalSpy accepted: SignalSpy { signalName: "accepted" }
    property SignalSpy rejected: SignalSpy { signalName: "rejected" }

    function show(broken) {
        return showWith(checks.make(broken === true));
    }

    function showWith(made) {
        check = made;
        accepted.target = check;
        rejected.target = check;
        accepted.clear();
        rejected.clear();
        screen = createTemporaryObject(component, tests, { check: check });
        verify(screen);
        waitForRendering(screen);
        return screen;
    }

    function type(text) {
        for (const letter of text)
            keyClick(letter);
    }

    // Every word that shows.
    function words(item, list) {
        list = list ?? [];
        if (!item.visible || item.opacity === 0)
            return list;
        if (typeof item.text === "string" && item.text !== "")
            list.push(item.text);
        for (const child of item.children)
            words(child, list);
        return list;
    }

    function init() {
        Theme.reduceMotion = false;
        setup.connectKeyboard(false);
        setup.connectTouchScreen(false);
        tests.width = 1280;
        tests.height = 800;
    }

    function test_what_it_shows() {
        show();
        const all = words(screen);
        verify(all.includes("Alice Liddell"));
        verify(all.includes("AL"));
        verify(findChild(screen, "time").text !== "");
        verify(findChild(screen, "date").text !== "");
        // Nothing here loses the person's work.
        for (const word of all)
            verify(!/restart|shut|log out/i.test(word), word);
    }

    function test_the_password_opens_it() {
        show();
        const field = findChild(screen, "passwordField");
        verify(field.activeFocus);
        type("secret");
        compare(field.text, "secret");
        compare(field.displayText, "\u2022".repeat(6));
        keyClick(Qt.Key_Return);
        compare(field.text, "");
        verify(!field.enabled);
        accepted.wait(3000);
        compare(rejected.count, 0);
        // Nothing more can be typed while the lock goes.
        verify(!field.enabled);
    }

    function test_a_wrong_password() {
        show();
        const field = findChild(screen, "passwordField");
        const message = findChild(screen, "message");
        verify(!message.visible);
        type("nope");
        mouseClick(findChild(field, "submitButton"));
        tryVerify(() => field.shakeOffset !== 0);
        compare(message.text, "Incorrect password. Try again.");
        verify(message.visible);
        tryCompare(field, "shakeOffset", 0);
        // The next one is typed at once.
        verify(field.activeFocus);
        type("s");
        verify(!message.visible);
        type("ecret");
        keyClick(Qt.Key_Return);
        accepted.wait(3000);
    }

    function test_reduce_motion_does_not_shake() {
        Theme.reduceMotion = true;
        show();
        const field = findChild(screen, "passwordField");
        type("nope");
        keyClick(Qt.Key_Return);
        rejected.wait(3000);
        wait(80);
        compare(field.shakeOffset, 0);
        verify(findChild(screen, "message").visible);
    }

    function test_a_fault_does_not_blame_the_person() {
        show(true);
        type("secret");
        keyClick(Qt.Key_Return);
        rejected.wait(3000);
        compare(findChild(screen, "message").text, "The password could not be checked. Try again.");
        compare(accepted.count, 0);
    }

    function test_escape_empties_the_field() {
        show();
        const field = findChild(screen, "passwordField");
        type("abc");
        keyClick(Qt.Key_Escape);
        compare(field.text, "");
        // An empty field asks nothing.
        keyClick(Qt.Key_Return);
        verify(!check.checking);
    }

    function test_the_field_keeps_the_keys() {
        show();
        const field = findChild(screen, "passwordField");
        keyClick(Qt.Key_Tab);
        mouseClick(screen, 20, 20);
        type("x");
        compare(field.text, "x");
    }

    function test_on_screen_keyboard() {
        show();
        const field = findChild(screen, "passwordField");
        verify(!screen.keyboardShown);
        mouseClick(field, 40, field.height / 2);
        verify(screen.keyboardShown);
        tryCompare(screen, "keyboardUp", 1);
        for (const letter of "secret")
            mouseClick(findChild(screen, "key " + letter));
        compare(field.text, "secret");
        // The field is above the keyboard.
        const under = field.mapToItem(screen, 0, field.height).y;
        verify(under <= findChild(screen, "keyboard").y, under);
        // Connecting a keyboard hides it.
        setup.connectKeyboard(true);
        tryVerify(() => !screen.keyboardShown);
        // With one, only the button opens it.
        mouseClick(field, 40, field.height / 2);
        verify(!screen.keyboardShown);
        tryCompare(screen, "keyboardUp", 0);
        mouseClick(findChild(screen, "keyboardButton"));
        verify(screen.keyboardShown);
    }

    // A finger on a small screen, where the round button is 3 mm across: at
    // the field's end, a little beside it or slipping off it, it is pressed.
    function test_a_finger_beside_the_button_data() {
        return [{ tag: "on it", dx: 0, dy: 0, slip: 0 }, { tag: "right of it", dx: 28, dy: 0, slip: 0 },
                { tag: "above it", dx: 0, dy: -26, slip: 0 }, { tag: "under it", dx: 0, dy: 26, slip: 0 },
                { tag: "left of it", dx: -20, dy: 0, slip: 0 }, { tag: "slips off it", dx: 4, dy: 4, slip: 20 }];
    }
    function test_a_finger_beside_the_button(data) {
        tests.width = 640;
        tests.height = 480;
        show();
        const field = findChild(screen, "passwordField");
        mouseClick(field, 40, field.height / 2);
        tryCompare(screen, "keyboardUp", 1);
        type("nope");
        const button = findChild(field, "submitButton");
        const at = button.mapToItem(screen, button.width / 2 + data.dx, button.height / 2 + data.dy);
        const touch = touchEvent(screen);
        touch.press(0, screen, at.x, at.y).commit();
        if (data.slip > 0)
            touch.move(0, screen, at.x + data.slip, at.y).commit();
        touch.release(0, screen, at.x + data.slip, at.y).commit();
        compare(field.text, "");
        verify(!field.enabled);
        rejected.wait(3000);
    }

    // The rest of the field is for the text.
    function test_the_field_beside_the_button() {
        show();
        type("nope");
        const field = findChild(screen, "passwordField");
        mouseClick(field, field.width - 70, field.height / 2);
        compare(field.text, "nope");
        verify(field.enabled);
    }

    // It says at once that the press was taken.
    function test_the_button_turns_while_the_password_is_checked() {
        show();
        const field = findChild(screen, "passwordField");
        const turning = findChild(field, "checking");
        verify(!turning.visible);
        type("nope");
        mouseClick(findChild(field, "submitButton"));
        verify(turning.visible && turning.running);
        rejected.wait(3000);
        verify(!turning.visible);
    }

    // No press falls between two keys.
    function test_between_the_keys() {
        tests.width = 640;
        tests.height = 480;
        show();
        const field = findChild(screen, "passwordField");
        mouseClick(field, 40, field.height / 2);
        tryCompare(screen, "keyboardUp", 1);
        const g = findChild(screen, "key g");
        // For a finger, on this screen.
        verify(g.height >= 46, g.height);
        mouseClick(g, g.width + 2, g.height / 2);
        mouseClick(g, -2, g.height / 2);
        mouseClick(g, g.width / 2, -2);
        mouseClick(g, g.width / 2, g.height + 2);
        compare(field.text, "gggg");
        mouseClick(g, g.width + 5, g.height / 2);
        compare(field.text, "ggggh");
        const enter = findChild(screen, "key return");
        mouseClick(enter, enter.width + 2, enter.height + 2);
        compare(field.text, "");
        rejected.wait(3000);
    }

    function test_small_screens_data() {
        return [{ tag: "touch", w: 800, h: 480 }, { tag: "upright", w: 480, h: 800 }, { tag: "small", w: 480, h: 320 }];
    }
    function test_small_screens(data) {
        tests.width = data.w;
        tests.height = data.h;
        show();
        const field = findChild(screen, "passwordField");
        const at = field.mapToItem(screen, 0, 0);
        verify(at.x >= 0 && at.x + field.width <= data.w, at.x);
        verify(at.y + field.height <= data.h, at.y);
        mouseClick(field, 40, field.height / 2);
        tryCompare(screen, "keyboardUp", 1);
        const up = field.mapToItem(screen, 0, 0);
        verify(up.y >= 0 && up.y + field.height <= findChild(screen, "keyboard").y, up.y);
    }

    function tap(digits) {
        for (const digit of digits)
            mouseClick(findChild(screen, "passcode " + digit));
    }

    function test_without_a_passcode_nothing_of_it_shows() {
        show();
        verify(!findChild(screen, "passcodePane").visible);
        verify(!findChild(screen, "usePasscode").visible);
    }

    // The sixth digit opens it: nothing else to press.
    function test_the_passcode_opens_it() {
        showWith(checks.makeWithPasscode(5));
        const pane = findChild(screen, "passcodePane");
        verify(pane.visible);
        verify(!findChild(screen, "passwordField").visible);
        verify(!findChild(screen, "keyboardButton").visible);
        tap("12345");
        compare(pane.text, "12345");
        verify(!check.checking);
        tap("6");
        compare(pane.text, "");
        verify(pane.busy);
        accepted.wait(3000);
        compare(rejected.count, 0);
    }

    // A number counts when the finger comes down, also where it slips off.
    function test_a_finger_that_slips() {
        showWith(checks.makeWithPasscode(5));
        const key = findChild(screen, "passcode 5");
        const at = key.mapToItem(screen, key.width / 2, key.height / 2);
        const touch = touchEvent(screen);
        touch.press(0, screen, at.x, at.y).commit();
        compare(findChild(screen, "passcodePane").text, "5");
        touch.move(0, screen, at.x + 3 * key.width, at.y).commit();
        touch.release(0, screen, at.x + 3 * key.width, at.y).commit();
        compare(findChild(screen, "passcodePane").text, "5");
        // Between two of them it is one of them.
        mouseClick(key, key.width + 4, key.height / 2);
        compare(findChild(screen, "passcodePane").text, "55");
        mouseClick(findChild(screen, "passcode erase"));
        compare(findChild(screen, "passcodePane").text, "5");
    }

    function test_a_wrong_passcode() {
        showWith(checks.makeWithPasscode(5));
        const pane = findChild(screen, "passcodePane");
        tap("000000");
        tryVerify(() => pane.shakeOffset !== 0);
        compare(findChild(screen, "passcodeMessage").text, "Wrong passcode. Try again.");
        compare(pane.text, "");
        // The next one at once.
        tap("1");
        verify(findChild(screen, "passcodeMessage").text !== "Wrong passcode. Try again.");
        tap("23456");
        accepted.wait(3000);
    }

    function test_too_many_wrong_ones() {
        showWith(checks.makeWithPasscode(2));
        tap("000000");
        rejected.wait(3000);
        tap("111111");
        rejected.wait(3000);
        verify(!findChild(screen, "passcodePane").visible);
        verify(!findChild(screen, "usePasscode").visible);
        const message = findChild(screen, "message");
        verify(message.visible);
        compare(message.text, "Too many wrong passcodes. Enter your password.");
        const field = findChild(screen, "passwordField");
        verify(field.visible && field.activeFocus);
        type("secret");
        keyClick(Qt.Key_Return);
        accepted.wait(3000);
    }

    // At a monitor the digits are typed; the buttons are there without a
    // keyboard, and always at a touch screen.
    function test_typed_on_a_keyboard() {
        setup.connectKeyboard(true);
        showWith(checks.makeWithPasscode(5));
        const pane = findChild(screen, "passcodePane");
        const pad = findChild(screen, "passcodePad");
        tryVerify(() => !pad.visible);
        compare(findChild(screen, "passcodeMessage").text, "Type your passcode");
        type("12x3");
        compare(pane.text, "123");
        keyClick(Qt.Key_Backspace);
        compare(pane.text, "12");
        keyClick(Qt.Key_Escape);
        compare(pane.text, "");
        setup.connectTouchScreen(true);
        tryVerify(() => pad.visible);
        type("12");
        tap("34");
        setup.connectTouchScreen(false);
        tryVerify(() => !pad.visible);
        setup.connectKeyboard(false);
        tryVerify(() => pad.visible);
        type("56");
        accepted.wait(3000);
    }

    function test_the_password_instead() {
        showWith(checks.makeWithPasscode(5));
        const pane = findChild(screen, "passcodePane");
        const field = findChild(screen, "passwordField");
        tap("12");
        mouseClick(findChild(screen, "usePassword"));
        verify(!pane.visible && field.visible && field.activeFocus);
        mouseClick(findChild(screen, "usePasscode"));
        verify(pane.visible && !field.visible);
        compare(pane.text, "");
        type("12");
        compare(pane.text, "12");
        mouseClick(findChild(screen, "usePassword"));
        type("secret");
        keyClick(Qt.Key_Return);
        accepted.wait(3000);
    }

    function test_the_passcode_keeps_the_keys() {
        showWith(checks.makeWithPasscode(5));
        keyClick(Qt.Key_Tab);
        mouseClick(screen, 5, 5);
        type("1");
        compare(findChild(screen, "passcodePane").text, "1");
    }

    // Everything is on the screen, nothing over another, and the buttons are
    // large enough for a finger.
    function test_the_passcode_fits_data() {
        return [{ tag: "monitor", w: 1920, h: 1080 }, { tag: "small monitor", w: 1280, h: 720 },
                { tag: "Whisplay", w: 640, h: 480 }, { tag: "Whisplay upright", w: 480, h: 640 },
                { tag: "touch", w: 800, h: 480 }, { tag: "upright", w: 480, h: 800 }];
    }
    function test_the_passcode_fits(data) {
        tests.width = data.w;
        tests.height = data.h;
        showWith(checks.makeWithPasscode(5));
        const pane = findChild(screen, "passcodePane");
        const box = item => item.mapToItem(screen, 0, 0, item.width, item.height);
        for (const name of ["passcodeDots", "passcode 1", "passcode 3", "passcode 0", "passcode erase", "usePassword"]) {
            const at = box(findChild(pane, name));
            verify(at.x >= 0 && at.x + at.width <= data.w, name + " " + at);
            verify(at.y >= 0 && at.y + at.height <= data.h, name + " " + at);
        }
        verify(findChild(pane, "passcode 1").width >= 44);
        const apart = (a, b) => a.x + a.width <= b.x || b.x + b.width <= a.x || a.y + a.height <= b.y || b.y + b.height <= a.y;
        const around = box(pane);
        verify(apart(box(findChild(screen, "date")), around), "date " + box(findChild(screen, "date")) + around);
        verify(apart(box(findChild(screen, "card")), around), "card " + box(findChild(screen, "card")) + around);
        verify(apart(box(findChild(screen, "card")), box(findChild(screen, "date"))), "card and date");
    }
}
