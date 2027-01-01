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
        check = checks.make(broken === true);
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
}
