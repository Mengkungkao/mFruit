// Drives the login screen (MFruit.Greeter's LoginScreen) through a scenario
// against tests/fake_greetd.py, then prints one line, PROBE <json>.
//
//   qml -I desktop/themes -I <MFruit.Greeter's directory> greeter-probe.qml \
//       -- <scenario> <greetd socket> <passwd file> <login.defs file> <passcode folder>
//
// Scenarios: login (a wrong password, then the right one), remember (the
// last user is chosen), note (an info message before the password), nobody
// (no users to list: the name is typed), unreachable (no greetd), and for
// the on-screen keyboard none-connected (the field opens it, and its keys log
// in), connected (only the button does), keyboard-name (it types a name, then
// a password) and small (where things are on an 800x480 screen, without it
// and with it). With a passcode: passcode (a wrong one, then the right one),
// passcode-typed (on a connected keyboard), passcode-spent (wrong too often,
// then the password), passcode-people (only one of two has one), change-user
// (the button for it, its list, and somebody who is not in it),
// passcode-turns (the dots turn into the password field, and back) and
// passcode-fits and password-fits (where things are on screens of several
// sizes). After wrong ones the next has to wait: waits (the passcode, and the
// password logs in meanwhile), waits-begin (a wrong password is the one too
// many), waits-people (only one of two waits), waits-list (it ends while the
// list of people is open) and waits-fits.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Greeter

Window {
    id: window

    readonly property var args: Qt.application.arguments.slice(Qt.application.arguments.indexOf("--") + 1)
    readonly property string scenario: args[0]
    property var result: ({})
    property int step: 0
    property int waited: 0
    property bool started: false
    property bool done: false
    // When the indicator began to turn, when greetd had the session ready,
    // and when the screen had faded to black, in ms.
    property double welcomedAt: 0
    property double startedAt: 0
    property double doneAt: 0

    width: 1024
    height: 700
    visible: true

    function finish() {
        console.info("PROBE " + JSON.stringify(result));
        Qt.callLater(Qt.quit);
    }

    function users() {
        const list = [];
        for (let i = 0; i < screen.users.count; i++)
            list.push({ name: screen.users.nameAt(i), realName: screen.users.realNameAt(i), initials: screen.users.initialsAt(i),
                        picture: screen.users.pictureAt(i).toString() !== "" });
        return list;
    }

    function type(text) {
        screen.passwordField.text = text;
        screen.submit();
    }

    readonly property bool idle: screen.client.state === GreetdClient.Idle

    function find(item, name, onlyVisible) {
        if (item.objectName === name && (item.visible || !onlyVisible))
            return item;
        for (let i = 0; i < item.children.length; i++) {
            const found = find(item.children[i], name, onlyVisible);
            if (found)
                return found;
        }
        return null;
    }

    // The on-screen keyboard is up.
    readonly property bool keyboardUp: screen.keyboardUp === 1

    // Clicks the on-screen keyboard's keys that show, by what they type or
    // are called.
    function press(...keys) {
        for (const key of keys) {
            const button = find(screen, "key " + key, true);
            if (!button)
                throw new Error("no key " + key);
            button.click();
        }
    }

    // Every character the keyboard has, on all of its pages.
    function everyKey() {
        const found = new Set();
        const collect = item => {
            if (item.objectName.startsWith("key ") && item.objectName.length === 5 && item.visible)
                found.add(item.text);
            for (const child of item.children)
                collect(child);
        };
        for (const keys of [[], ["shift"], ["shift", "numbers"], ["symbols"], ["letters"]]) {
            press(...keys);
            collect(screen);
        }
        return Array.from(found).sort().join("");
    }

    // Where the parts that show begin and end, from the top.
    function places() {
        const at = {};
        for (const name of ["clock", "changeUser", "avatar", "userName", "passwordField", "keyboard"]) {
            const item = find(screen, name, true);
            if (item && item.opacity > 0)
                at[name] = [Math.round(item.mapToItem(screen, 0, 0).y), Math.round(item.mapToItem(screen, 0, item.height).y)];
        }
        return at;
    }

    function keyboard() {
        const button = find(screen, "keyboardButton");
        return { shown: screen.keyboardShown, button: button.visible, power: find(screen, "powerRow").enabled,
                 focus: screen.passwordField.activeFocus || screen.nameField.activeFocus };
    }

    // Once the password is right: the indicator turns, the field fades, and
    // Restart and Shut Down can no longer be pressed.
    function welcome() {
        return { welcoming: screen.welcoming, running: find(screen, "welcome").running,
                 fieldFaded: screen.passwordField.fadedOut, powerEnabled: find(screen, "powerRow").enabled };
    }
    function passcode() {
        const pane = screen.passcodePane;
        // Which one takes what is typed: the other is still fading.
        return { pane: pane.visible && pane.active, pad: pane.active && find(screen, "passcodePad").visible,
                 field: screen.passwordField.visible && screen.passwordField.active,
                 error: pane.errorText, focus: pane.activeFocus || screen.passwordField.activeFocus };
    }

    // Who logs in, and the list to choose from.
    function people() {
        const list = [];
        const collect = item => {
            if (item.objectName.startsWith("person ") && item.visible && screen.choosing)
                list.push([item.mapToItem(screen, 0, 0).y, item.objectName.slice(7)]);
            for (const child of item.children)
                collect(child);
        };
        collect(screen);
        list.sort((a, b) => a[0] - b[0]);
        return { user: screen.userName, list: list.map(row => row[1]), name: screen.nameField.visible, passcode: screen.passcode,
                 typing: screen.passcodePane.activeFocus || screen.passwordField.activeFocus || screen.nameField.activeFocus };
    }

    // What the screen says while something has to wait.
    function waiting() {
        const pane = find(screen, "waitPane");
        return { held: screen.held, says: find(pane, "waitText").text, other: find(pane, "waitOther").visible ? find(pane, "waitOther").text : "",
                 pane: screen.passcodePane.enabled, field: screen.passwordField.enabled && !screen.passwordField.fadedOut,
                 keyboard: screen.keyboardShown, button: find(screen, "keyboardButton").enabled };
    }

    // How far the dots have turned into the field, where the middle of each
    // is, and whether the on-screen keyboard comes with it.
    function turning() {
        const middle = name => {
            const item = find(screen, name);
            return item.mapToItem(screen, item.width / 2, item.height / 2);
        };
        const dots = middle("passcodeDots");
        const field = middle("passwordShape");
        return { mix: screen.mix, apart: Math.max(Math.abs(dots.x - field.x), Math.abs(dots.y - field.y)),
                 keyboard: screen.keyboardShown };
    }

    // The number buttons.
    function pad(digits) {
        for (const digit of digits)
            find(screen, "passcode " + digit).entered();
    }

    // The size there is now, and the box of everything that shows.
    function measure() {
        const boxes = {};
        const typed = screen.held ? ["waitRing", "waitTitle", "waitText", "waitOther"]
                                  : ["passcodeDots", "passcodePad", "usePassword", "passcode 1", "passwordField", "usePasscode"];
        for (const name of ["clock", "smallClock", "changeUser", "card", "powerRow"].concat(typed)) {
            const item = find(screen, name, true);
            if (item && item.opacity > 0) {
                const at = item.mapToItem(screen, 0, 0, item.width, item.height);
                boxes[name] = [at.x, at.y, at.x + at.width, at.y + at.height].map(Math.round);
            }
        }
        result.sizes = (result.sizes ?? []).concat([{ width: screen.width, height: screen.height, boxes: boxes }]);
    }

    readonly property var fits: [[1920, 1080], [1280, 720], [640, 480], [480, 640], [800, 480], [480, 800]].map(size => (
        { run: () => { measure(); window.width = size[0]; window.height = size[1]; },
          until: () => screen.width === size[0] && screen.height === size[1] }
    )).concat([{ run: () => measure(), until: () => true }])

    readonly property var scenarios: ({
        login: [
            { run: () => { result.users = users(); result.pictured = find(screen, "avatar").pictured; result.currentUser = screen.currentUser; type("nope"); },
              until: () => idle && screen.errorText !== "" },
            { run: () => { result.afterWrong = { errorText: screen.errorText, field: screen.passwordField.text, state: screen.client.state };
                           type("secret"); },
              until: () => window.started },
            { run: () => { result.state = screen.client.state; result.welcome = welcome(); }, until: () => window.done },
            // The indicator turned for welcomeTime at least, then the screen
            // faded to black, and only then could the greeter quit.
            { run: () => { result.leave = { turned: Math.round(window.doneAt - window.welcomedAt),
                                             afterStarted: Math.round(window.doneAt - window.startedAt),
                                             welcomeTime: screen.welcomeTime, opacity: screen.opacity }; },
              until: () => true }
        ],
        remember: [
            { run: () => { result.currentUser = screen.currentUser; result.userName = screen.userName; }, until: () => true }
        ],
        note: [
            { run: () => type("secret"), until: () => window.started },
            { run: () => { result.message = screen.client.message; }, until: () => true }
        ],
        nobody: [
            { run: () => { result.nameFieldVisible = screen.nameField.visible; screen.nameField.text = " alice ";
                           result.userName = screen.userName; type("secret"); },
              until: () => window.started },
            { run: () => {}, until: () => true }
        ],
        unreachable: [
            { run: () => type("secret"), until: () => screen.client.state === GreetdClient.Failed },
            { run: () => { result.message = screen.client.message; result.busy = screen.busy; }, until: () => true }
        ],
        "none-connected": [
            { run: () => { result.start = keyboard(); screen.passwordField.pressed(null); result.pressed = keyboard(); },
              until: () => keyboardUp },
            { run: () => { result.keys = everyKey(); type("nope"); },
              until: () => idle && screen.errorText !== "" },
            // It stays after a wrong password. Shift is for one letter, twice
            // for more; a key says the message has been read.
            { run: () => { result.afterWrong = keyboard();
                           press("s", "shift", "e", "c", "shift", "shift", "r", "e", "shift", "t", "numbers", "1", "symbols", "#", "letters", "space", "a");
                           result.typed = screen.passwordField.text; result.error = screen.errorText; }, until: () => true }
        ],
        connected: [
            { run: () => { screen.passwordField.pressed(null); result.pressed = keyboard();
                           find(screen, "keyboardButton").click(); result.button = keyboard(); },
              until: () => keyboardUp },
            { run: () => { press("hide"); result.hidden = keyboard(); }, until: () => screen.keyboardUp === 0 },
            { run: () => {}, until: () => true }
        ],
        small: [
            { run: () => { window.width = 800; window.height = 480; }, until: () => screen.height === 480 },
            { run: () => { result.rest = places(); screen.passwordField.pressed(null); },
              until: () => keyboardUp && find(screen, "clock").opacity === 0 },
            { run: () => { result.typing = places(); }, until: () => true }
        ],
        passcode: [
            { run: () => {}, until: () => find(screen, "passcodePad").visible },
            { run: () => { result.start = passcode(); pad("000000"); result.sent = screen.passcodePane.text; },
              until: () => idle && screen.passcodePane.errorText !== "" },
            { run: () => { result.afterWrong = passcode(); pad("123456"); }, until: () => window.started },
            { run: () => { result.welcome = { running: find(screen, "welcome").running, faded: screen.passcodePane.fadedOut,
                                              power: find(screen, "powerRow").enabled }; },
              until: () => window.done },
            { run: () => {}, until: () => true }
        ],
        "passcode-typed": [
            { run: () => {}, until: () => !find(screen, "passcodePad").visible },
            { run: () => { result.start = passcode(); for (const digit of "123456") screen.passcodePane.enter(digit); },
              until: () => window.started },
            { run: () => {}, until: () => true }
        ],
        "passcode-spent": [
            { run: () => pad("000000"), until: () => idle && screen.errorText !== "" },
            { run: () => { result.spent = passcode(); result.error = screen.errorText; type("secret"); },
              until: () => window.started },
            { run: () => {}, until: () => true }
        ],
        "passcode-people": [
            { run: () => { result.alice = passcode(); screen.chooseUser(1); result.bob = passcode();
                           screen.chooseUser(0); result.again = passcode();
                           find(screen, "usePassword").click(); result.password = passcode();
                           result.back = find(screen, "usePasscode").visible;
                           find(screen, "usePasscode").click(); result.passcode = passcode(); }, until: () => true }
        ],
        "change-user": [
            { run: () => { result.start = people(); find(screen, "changeUser").click(); },
              until: () => find(screen, "userList").opacity === 1 },
            { run: () => { result.open = people(); find(screen, "person bob", true).click(); result.bob = people(); },
              until: () => !find(screen, "userList").visible },
            { run: () => { find(screen, "changeUser").click(); find(screen, "person other", true).click();
                           result.other = people(); screen.nameField.text = "carol"; result.typed = screen.userName;
                           find(screen, "changeUser").click(); screen.closeList(); result.closed = people();
                           find(screen, "changeUser").click(); find(screen, "person alice", true).click();
                           result.again = people(); }, until: () => true }
        ],
        "passcode-turns": [
            { run: () => find(screen, "usePassword").click(), until: () => screen.mix > 0.2 },
            // Back again before it has ended: it goes on from there.
            { run: () => { result.half = turning(); screen.usePassword(false); result.turned = turning(); },
              until: () => screen.mix === 0 },
            { run: () => { result.back = passcode(); screen.usePassword(true); }, until: () => screen.mix === 1 },
            { run: () => { result.end = turning(); result.password = passcode(); }, until: () => true }
        ],
        "passcode-fits": fits,
        "password-fits": [{ run: () => screen.usePassword(true), until: () => screen.mix === 1 }].concat(fits),
        waits: [
            { run: () => { result.start = waiting(); screen.passcodePane.enter("1"); screen.submit();
                           result.typed = screen.passcodePane.text; find(screen, "waitOther").click(); },
              until: () => screen.mix === 1 },
            { run: () => { result.password = waiting(); screen.keyboardShown = false; type("secret"); }, until: () => window.started },
            { run: () => {}, until: () => true }
        ],
        "waits-begin": [
            { run: () => { screen.keyboardShown = true; type("nope"); }, until: () => idle && screen.held },
            { run: () => { result.begun = waiting(); result.error = screen.errorText; screen.passwordField.text = "secret"; screen.submit(); },
              until: () => true },
            { run: () => { result.state = screen.client.state; }, until: () => !screen.held },
            { run: () => { result.after = waiting(); type("secret"); }, until: () => window.started },
            { run: () => {}, until: () => true }
        ],
        "waits-people": [
            { run: () => { result.alice = waiting(); screen.chooseUser(1); result.bob = waiting();
                           screen.chooseUser(0); result.again = waiting();
                           screen.chooseUser(-1); result.other = waiting(); }, until: () => true }
        ],
        "waits-list": [
            { run: () => { result.start = waiting(); find(screen, "changeUser").click(); }, until: () => !screen.held },
            { run: () => { result.listed = find(screen, "userList").activeFocus; screen.closeList(); result.typing = people().typing; },
              until: () => true }
        ],
        "waits-fits": fits,
        "keyboard-name": [
            { run: () => screen.nameField.pressed(null), until: () => keyboardUp },
            { run: () => { press("a", "l", "i", "c", "e"); result.name = screen.nameField.text;
                           press("return"); result.onPassword = screen.passwordField.activeFocus;
                           press("s", "e", "x", "backspace", "c", "r", "e", "t"); result.password = screen.passwordField.text; press("return"); },
              until: () => window.started },
            { run: () => { result.shownStill = screen.keyboardShown; }, until: () => true }
        ]
    })

    LoginScreen {
        id: screen

        anchors.fill: parent
        client.socketPath: window.args[1]
        users.passwdFile: window.args[2]
        users.loginDefsFile: window.args[3]
        users.passcodeFolder: window.args[4]
        onWelcomingChanged: {
            if (welcoming)
                window.welcomedAt = Date.now();
        }
        onSessionStarted: {
            window.startedAt = Date.now();
            window.started = true;
        }
        onDone: {
            window.doneAt = Date.now();
            window.done = true;
        }
    }

    Timer {
        interval: 20
        repeat: true
        running: true
        onTriggered: {
            const steps = window.scenarios[window.scenario];
            if (window.step === 0 && window.waited === 0) {
                steps[0].run();
                window.waited = 1;
                return;
            }
            if (steps[window.step].until()) {
                window.step++;
                window.waited = 0;
                if (window.step >= steps.length) {
                    stop();
                    window.finish();
                    return;
                }
                steps[window.step].run();
                window.waited = 1;
            } else if (++window.waited > 250) {
                stop();
                window.result.timedOut = window.step;
                window.result.clientState = screen.client.state;
                window.result.message = screen.client.message;
                window.finish();
            }
        }
    }
}
