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

    // Woken, and everything in its place.
    function showWith(made) {
        showTime(made);
        screen.wake();
        tryCompare(screen, "reveal", 1);
        tryCompare(screen, "keyboardUp", screen.keyboardShown ? 1 : 0);
        return screen;
    }

    // As it is first: the time.
    function showTime(made) {
        check = made;
        accepted.target = check;
        rejected.target = check;
        accepted.clear();
        rejected.clear();
        screen = createTemporaryObject(component, tests, { check: check });
        verify(screen);
        screen.waits.folder = setup.waitFolder();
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
        setup.keepWait("wait", 0, 0);
        setup.keepWait("password-wait", 0, 0);
        tests.width = 1280;
        tests.height = 800;
    }

    function test_what_it_shows() {
        setup.connectKeyboard(true);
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

    // The one chosen in Settings, in the place of the initials.
    function test_their_picture() {
        const screen = show();
        const avatar = findChild(screen, "avatar");
        verify(!avatar.pictured);
        compare(avatar.initials, "AL");
        screen.picture = "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGP4z8AAAAMBAQDJ/pLvAAAAAElFTkSuQmCC";
        tryCompare(avatar, "pictured", true);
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
        // With no keyboard it is there at once; put away, the field brings it.
        verify(screen.keyboardShown);
        mouseClick(findChild(screen, "key hide"));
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
        verify(at.y >= 0 && at.y + field.height <= data.h, at.y);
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
        verify(!screen.keyboardShown);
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
        tryCompare(findChild(screen, "passcodePane"), "visible", false);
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
        // The keys are its at once, and the keyboard comes in the same movement.
        verify(field.activeFocus && screen.keyboardShown);
        tryVerify(() => !pane.visible && field.visible);
        tryCompare(screen, "keyboardUp", 1);
        mouseClick(findChild(screen, "key hide"));
        tryCompare(screen, "keyboardUp", 0);
        mouseClick(findChild(screen, "usePasscode"));
        verify(pane.activeFocus);
        tryVerify(() => pane.visible && !field.visible);
        compare(pane.text, "");
        type("12");
        compare(pane.text, "12");
        mouseClick(findChild(screen, "usePassword"));
        type("secret");
        keyClick(Qt.Key_Return);
        accepted.wait(3000);
    }

    // The dots and the field stay in one place while they turn into each
    // other, and a change of mind halfway goes back from there.
    function test_one_turns_into_the_other() {
        setup.connectKeyboard(true);
        showWith(checks.makeWithPasscode(5));
        const pane = findChild(screen, "passcodePane");
        const field = findChild(screen, "passwordField");
        const shape = findChild(screen, "passwordShape");
        const dots = findChild(screen, "passcodeDots");
        const middle = item => item.mapToItem(screen, item.width / 2, item.height / 2);
        screen.usePassword(true);
        verify(shape.width < 200 && shape.height < 20, shape.width);
        tryVerify(() => screen.mix > 0.2 && screen.mix < 0.9);
        const halfway = screen.mix;
        verify(!findChild(field, "cursor").visible);
        verify(Math.abs(middle(dots).x - middle(shape).x) < 2, middle(dots).x + " " + middle(shape).x);
        verify(Math.abs(middle(dots).y - middle(shape).y) < 2, middle(dots).y + " " + middle(shape).y);
        screen.usePassword(false);
        fuzzyCompare(screen.mix, halfway, 0.1);
        type("1");
        compare(pane.text, "1");
        compare(field.text, "");
        tryCompare(field, "visible", false);
    }

    function test_reduce_motion_only_fades() {
        Theme.reduceMotion = true;
        showWith(checks.makeWithPasscode(5));
        const line = screen.entryPlaces.passwordLine;
        screen.keyboardShown = false;
        screen.usingPassword = true;
        fuzzyCompare(screen.entryPlaces.line, line, 1);
        compare(screen.place, 1);
        verify(screen.mix < 1);
        tryCompare(screen, "mix", 1);
        compare(screen.drift, 0);
    }

    // First the time, and nothing that can be pressed by accident.
    function test_first_the_time() {
        showTime(checks.makeWithPasscode(5));
        compare(screen.reveal, 0);
        verify(!findChild(screen, "entry").visible);
        compare(findChild(screen, "clock").opacity, 1);
        compare(findChild(screen, "restHint").text, "Swipe up to unlock");
        mouseClick(screen, 400, 300);
        verify(screen.entering);
        tryCompare(screen, "reveal", 1);
        compare(findChild(screen, "clock").opacity, 0);
        tryCompare(findChild(screen, "restHint"), "visible", false);
        compare(findChild(screen, "title").text, "Enter Passcode");
        // Escape goes back.
        keyClick(Qt.Key_Escape);
        tryCompare(findChild(screen, "entry"), "visible", false);
        compare(screen.reveal, 0);
    }

    // At a monitor the time stays.
    function test_at_a_monitor() {
        setup.connectKeyboard(true);
        showTime(checks.makeWithPasscode(5));
        tryCompare(screen, "padShown", false);
        verify(words(screen).includes("Alice Liddell"));
        compare(findChild(screen, "restHint").text, "Press any key to unlock");
        keyClick(Qt.Key_Shift);
        tryCompare(screen, "reveal", 1);
        compare(findChild(screen, "clock").opacity, 1);
        compare(findChild(screen, "passcodePane").text, "");
    }

    // The key that wakes it is the first one typed, unless it only wakes.
    function test_typed_while_the_time_shows_data() {
        return [{ tag: "digit", has: true, key: "1", into: "1" }, { tag: "letter", has: true, key: "x", into: "" },
                { tag: "password", has: false, key: "s", into: "s" }, { tag: "space", has: false, key: " ", into: "" }];
    }
    function test_typed_while_the_time_shows(data) {
        showTime(data.has ? checks.makeWithPasscode(5) : checks.make(false));
        keyClick(data.key);
        verify(screen.entering);
        compare(findChild(screen, data.has ? "passcodePane" : "passwordField").text, data.into);
        if (data.into === "")
            return;
        type(data.has ? "23456" : "ecret");
        if (!data.has)
            keyClick(Qt.Key_Return);
        accepted.wait(3000);
    }

    // It follows the finger; a short swipe goes back.
    function test_a_swipe() {
        showTime(checks.makeWithPasscode(5));
        const swipe = (far, step) => {
            const touch = touchEvent(screen);
            touch.press(0, screen, 640, 700).commit();
            for (let y = 0; y <= far; y += 10) {
                touch.move(0, screen, 640, 700 - y).commit();
                wait(step);
            }
            return touch;
        };
        let touch = swipe(60, 50);
        verify(screen.reveal > 0 && screen.reveal < 0.3, screen.reveal);
        verify(!screen.entering);
        wait(60);
        touch.release(0, screen, 640, 640).commit();
        tryCompare(screen, "reveal", 0);
        verify(!screen.entering);
        touch = swipe(200, 5);
        verify(screen.reveal > 0.5, screen.reveal);
        touch.release(0, screen, 640, 500).commit();
        verify(screen.entering);
        tryCompare(screen, "reveal", 1);
        tap("123456");
        accepted.wait(3000);
    }

    // Left alone, it is the time again, and nothing typed is left.
    function test_left_alone() {
        showTime(checks.makeWithPasscode(5));
        screen.patience = 400;
        screen.wake();
        screen.usePassword(true);
        for (const letter of "abcde") {
            wait(150);
            type(letter);
        }
        verify(screen.entering);
        tryVerify(() => !screen.entering);
        compare(findChild(screen, "passwordField").text, "");
        verify(!screen.keyboardShown && screen.passcode);
        tryCompare(screen, "reveal", 0);
        keyClick("1");
        compare(findChild(screen, "passcodePane").text, "1");
    }

    // Once it is right everything leaves, and the wallpaper is sharp.
    function test_it_leaves() {
        showWith(checks.makeWithPasscode(5));
        compare(screen.leave, 0);
        tap("123456");
        accepted.wait(3000);
        tryCompare(screen, "leave", 1);
        compare(findChild(screen, "entry").opacity, 0);
        mouseClick(screen, 300, 300);
        keyClick("1");
        compare(screen.leave, 1);
    }

    // A wallpaper that cannot be read leaves the gradient.
    function test_the_wallpaper() {
        screen = null;
        showTime(checks.makeWithPasscode(5));
        const image = findChild(screen, "wallpaper");
        verify(!image.visible && !findChild(screen, "veil").visible);
        ignoreWarning(/Cannot open/);
        screen.wallpaper = Qt.resolvedUrl("nothing.png");
        tryCompare(image, "status", Image.Error);
        verify(!image.visible);
        screen.wallpaper = Qt.resolvedUrl("wallpaper.svg");
        tryCompare(image, "status", Image.Ready);
        verify(image.visible && findChild(screen, "veil").visible);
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
        const title = findChild(screen, "title");
        if (title.visible)
            verify(box(title).y >= 0 && apart(box(title), box(findChild(pane, "passcodeDots"))), "title " + box(title));
        // With a keyboard: the time, who it is, and the dots.
        setup.connectKeyboard(true);
        tryCompare(screen, "padShown", false);
        // The line under the dots moves up with the next frame.
        tryVerify(() => box(findChild(screen, "usePassword")).y < box(findChild(screen, "passcodeDots")).y + 60);
        const order = ["date", "time", "userName", "passcodeDots", "usePassword"].map(name => box(findChild(screen, name)));
        for (let i = 1; i < order.length; i++)
            verify(order[i - 1].y + order[i - 1].height <= order[i].y, i + " " + order[i - 1] + order[i]);
        const last = order[order.length - 1];
        verify(last.y + last.height <= data.h, last);
    }

    // After wrong ones the next has to wait: nothing of it can be typed, and
    // the password can.
    function test_the_passcode_waits() {
        setup.keepWait("wait", 600, 600);
        showWith(checks.makeWithPasscode(5));
        const pane = findChild(screen, "passcodePane");
        const waiting = findChild(screen, "waitPane");
        verify(screen.held && screen.passcode);
        tryCompare(waiting, "opacity", 1);
        tryCompare(pane, "opacity", 0);
        let all = words(screen);
        verify(all.includes("Locked") && all.includes("Try again in 10 minutes"), all);
        for (const word of ["Enter Passcode", "Use Passcode", "1", "0"])
            verify(!all.includes(word), word);
        verify(findChild(screen, "waitRing").visible);
        type("123456");
        compare(pane.text, "");
        verify(!check.checking);

        mouseClick(findChild(screen, "waitOther"));
        verify(!screen.held && !screen.passcode && screen.keyboardShown);
        const field = findChild(screen, "passwordField");
        tryCompare(field, "opacity", 1);
        tryCompare(waiting, "visible", false);
        // And back: it waits still.
        screen.usePassword(false);
        verify(screen.held && !screen.keyboardShown);
        compare(findChild(screen, "waitOther").text, "Use Password");
        keyClick(Qt.Key_Return);
        verify(!screen.held && field.activeFocus);
        type("secret");
        keyClick(Qt.Key_Return);
        accepted.wait(3000);
    }

    // The one that makes it wait says nothing else.
    function test_a_wrong_passcode_makes_it_wait() {
        showWith(checks.makeWithPasscode(5));
        setup.keepWait("wait", 60, 60);
        tap("000000");
        rejected.wait(3000);
        verify(screen.held);
        const pane = findChild(screen, "passcodePane");
        compare(pane.errorText, "");
        compare(pane.shakeOffset, 0);
        verify(/^Try again in (1 minute|5[0-9] seconds)$/.test(findChild(screen, "waitText").text),
               findChild(screen, "waitText").text);
    }

    function test_a_wrong_password_makes_it_wait() {
        show();
        setup.keepWait("password-wait", 300, 300);
        type("nope");
        keyClick(Qt.Key_Return);
        rejected.wait(3000);
        verify(screen.held && !screen.keyboardShown);
        compare(screen.errorText, "");
        // There is no passcode to use instead.
        verify(!findChild(screen, "waitOther").visible);
        tryCompare(findChild(screen, "waitPane"), "opacity", 1);
        verify(!words(screen).includes("Use Passcode"));
    }

    function test_the_wait_ends() {
        setup.keepWait("password-wait", 2, 300);
        show();
        verify(screen.held && !screen.keyboardShown);
        const field = findChild(screen, "passwordField");
        type("x");
        compare(field.text, "");
        tryCompare(screen, "held", false, 4000);
        // What was typed meanwhile is not there, and it can be typed at once.
        verify(screen.keyboardShown && field.activeFocus);
        compare(field.text, "");
        // The last words stay while it fades.
        verify(/^Try again in [12] seconds?$/.test(findChild(screen, "waitText").text));
        type("secret");
        keyClick(Qt.Key_Return);
        accepted.wait(3000);
    }

    // The key that wakes it goes nowhere.
    function test_woken_while_it_waits() {
        setup.keepWait("wait", 2, 60);
        showTime(checks.makeWithPasscode(5));
        keyClick("1");
        verify(screen.entering && screen.held);
        compare(findChild(screen, "passcodePane").text, "");
        tryCompare(screen, "held", false, 4000);
        type("123456");
        accepted.wait(3000);
    }

    function test_both_wait() {
        setup.keepWait("wait", 3600, 3600);
        setup.keepWait("password-wait", 7200, 7200);
        showWith(checks.makeWithPasscode(5));
        compare(findChild(screen, "waitText").text, "Try again in 1 hour");
        verify(!findChild(screen, "waitOther").visible);
        screen.usePassword(true);
        compare(findChild(screen, "waitText").text, "Try again in 2 hours");
        verify(!findChild(screen, "waitOther").visible);
    }

    function test_how_long_data() {
        return [{ tag: "1", says: "1 second" }, { tag: "59", says: "59 seconds" }, { tag: "60", says: "1 minute" },
                { tag: "61", says: "2 minutes" }, { tag: "600", says: "10 minutes" }, { tag: "3541", says: "1 hour" },
                { tag: "3601", says: "1 hour 1 minute" }, { tag: "4800", says: "1 hour 20 minutes" },
                { tag: "7200", says: "2 hours" }];
    }
    function test_how_long(data) {
        show();
        compare(findChild(screen, "waitPane").spoken(Number(data.tag)), data.says);
    }

    function test_the_wait_fits_data() {
        return test_the_passcode_fits_data();
    }
    function test_the_wait_fits(data) {
        tests.width = data.w;
        tests.height = data.h;
        setup.keepWait("wait", 4800, 7200);
        showWith(checks.makeWithPasscode(5));
        const box = item => item.mapToItem(screen, 0, 0, item.width, item.height);
        const order = names => {
            const boxes = names.map(name => box(findChild(screen, name)));
            for (let i = 0; i < boxes.length; i++) {
                verify(boxes[i].x >= 0 && boxes[i].x + boxes[i].width <= data.w, names[i] + " " + boxes[i]);
                verify(boxes[i].y >= (i > 0 ? boxes[i - 1].y + boxes[i - 1].height : 0), names[i] + " " + boxes);
            }
            const last = boxes[boxes.length - 1];
            verify(last.y + last.height <= data.h, last);
        };
        tryCompare(findChild(screen, "waitPane"), "opacity", 1);
        verify(findChild(screen, "waitRing").visible);
        order(["waitRing", "waitTitle", "waitText", "waitOther"]);
        // At a monitor with a keyboard: under who it is, without the ring.
        setup.connectKeyboard(true);
        tryCompare(screen, "padShown", false);
        tryVerify(() => !findChild(screen, "waitRing").visible);
        wait(50);
        order(["date", "time", "userName", "waitTitle", "waitText", "waitOther"]);
    }
}
