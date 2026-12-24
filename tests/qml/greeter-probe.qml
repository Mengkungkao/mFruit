// Drives the login screen (MFruit.Greeter's LoginScreen) through a scenario
// against tests/fake_greetd.py, then prints one line, PROBE <json>.
//
//   qml -I desktop/themes -I <MFruit.Greeter's directory> greeter-probe.qml \
//       -- <scenario> <greetd socket> <passwd file> <login.defs file>
//
// Scenarios: login (a wrong password, then the right one), remember (the
// last user is chosen), note (an info message before the password), nobody
// (no users to list: the name is typed), unreachable (no greetd).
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
            list.push({ name: screen.users.nameAt(i), realName: screen.users.realNameAt(i), initials: screen.users.initialsAt(i) });
        return list;
    }

    function type(text) {
        screen.passwordField.text = text;
        screen.submit();
    }

    readonly property bool idle: screen.client.state === GreetdClient.Idle

    function find(item, name) {
        if (item.objectName === name)
            return item;
        for (let i = 0; i < item.children.length; i++) {
            const found = find(item.children[i], name);
            if (found)
                return found;
        }
        return null;
    }

    // Once the password is right: the indicator turns, the field fades, and
    // Restart and Shut Down can no longer be pressed.
    function welcome() {
        return { welcoming: screen.welcoming, running: find(screen, "welcome").running,
                 fieldFaded: screen.passwordField.fadedOut, powerEnabled: find(screen, "powerRow").enabled };
    }
    readonly property var scenarios: ({
        login: [
            { run: () => { result.users = users(); result.currentUser = screen.currentUser; type("nope"); },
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
        ]
    })

    LoginScreen {
        id: screen

        anchors.fill: parent
        client.socketPath: window.args[1]
        users.passwdFile: window.args[2]
        users.loginDefsFile: window.args[3]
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
