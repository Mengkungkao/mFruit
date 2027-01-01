// The dock's menu: what is in it for an app that runs, one that does not,
// one with several windows and one with no desktop file; Terminate last, in
// two presses; the keyboard; and where the card goes on the screen.
import QtQuick
import QtTest
import MFruit
import "../.."

Item {
    id: root

    width: 1280
    height: 720

    DockMenuPanel {
        id: panel

        width: root.width
        height: root.height
        topInset: 32
    }

    TestCase {
        name: "DockMenu"
        when: windowShown

        SignalSpy {
            id: chosen

            target: panel
            signalName: "chosen"
        }
        SignalSpy {
            id: dismissed

            target: panel
            signalName: "dismissed"
        }

        function theWindow(id, title, more) {
            return Object.assign({ id: id, title: title, active: false, minimized: false, maximized: false }, more ?? {});
        }
        function app(windows, more) {
            return Object.assign({ key: "thonny.desktop", name: "Thonny", desktopId: "thonny.desktop", pinned: false,
                                   windows: windows }, more ?? {});
        }

        function init() {
            Theme.reduceMotion = true;
            panel.width = 1280;
            panel.touch = false;
            panel.anchor = Qt.rect(620, 660, 40, 40);
            panel.canTerminate = true;
            panel.app = app([theWindow(7, "main.py")]);
            panel.begin();
            chosen.clear();
            dismissed.clear();
            mouseMove(panel, 2, 2);
            laidOut();
        }

        // The rows and the card are where they belong only after the next
        // polish, which wait(0) does not wait for: until then a press lands
        // on the menu as it was before.
        function laidOut() {
            verify(waitForPolish(root.Window.window));
        }

        function rows() {
            return panel.entries.filter(one => one.action !== "line").map(one => one.text);
        }
        function row(action, index) {
            const found = findChild(panel, "menuRow " + action + (index === undefined ? "" : " " + index));
            verify(found, action);
            return found;
        }
        function press(action, index) {
            laidOut();
            const item = row(action, index);
            mouseClick(item, item.width / 2, item.height / 2);
        }

        function test_what_is_in_it_data() {
            const one = theWindow(1, "main.py");
            return [
                { tag: "runs", app: app([one]), can: true,
                  rows: ["Minimise", "Full Screen", "Add to Dock", "Quit", "Terminate"] },
                { tag: "pinned and runs", app: app([one], { pinned: true }), can: true,
                  rows: ["Minimise", "Full Screen", "Remove from Dock", "Quit", "Terminate"] },
                { tag: "pinned, does not run", app: app([], { pinned: true }), can: false,
                  rows: ["Open", "Remove from Dock"] },
                { tag: "on the home screen", app: app([]), can: false, rows: ["Open", "Add to Dock"] },
                { tag: "no unit", app: app([one]), can: false,
                  rows: ["Minimise", "Full Screen", "Add to Dock", "Quit"] },
                { tag: "hangs before its window", app: app([], { pinned: true }), can: true,
                  rows: ["Open", "Remove from Dock", "Terminate"] },
                { tag: "no desktop file", app: app([one], { key: "appid:x", desktopId: "" }), can: false,
                  rows: ["Minimise", "Full Screen", "Quit"] },
                { tag: "in full screen", app: app([theWindow(1, "a", { maximized: true })]), can: false,
                  rows: ["Minimise", "Leave Full Screen", "Add to Dock", "Quit"] },
                { tag: "minimised", app: app([theWindow(1, "a", { minimized: true })]), can: false,
                  rows: ["Show", "Add to Dock", "Quit"] },
                { tag: "several", app: app([one, theWindow(2, "", { active: true })]), can: true,
                  rows: ["main.py", "Thonny", "Minimise", "Full Screen", "Add to Dock", "Quit", "Terminate"] },
            ];
        }
        function test_what_is_in_it(data) {
            panel.canTerminate = data.can;
            panel.app = data.app;
            compare(rows(), data.rows);
            // No line at an end, nor two together.
            const lines = panel.entries.map(one => one.action === "line");
            verify(!lines[0] && !lines[lines.length - 1]);
            verify(!lines.some((line, i) => line && lines[i + 1]));
        }

        function test_a_press_says_what_was_chosen() {
            panel.app = app([theWindow(4, "one"), theWindow(9, "two")]);
            press("window", 1);
            compare(chosen.signalArguments[0][0], "window");
            compare(chosen.signalArguments[0][1], 9);
            for (const action of ["minimize", "fullScreen", "pin", "quit"]) {
                chosen.clear();
                press(action);
                compare(chosen.count, 1, action);
                compare(chosen.signalArguments[0][0], action);
            }
        }

        // It loses what is not saved: asked once more in the same place, and
        // a double click is not two presses.
        function test_terminate_asks_once_more() {
            compare(panel.entries[panel.entries.length - 1].action, "terminate");
            compare(row("terminate").text, "Terminate");
            const before = row("terminate").mapToItem(panel, 0, 0);
            press("terminate");
            compare(chosen.count, 0);
            verify(panel.confirming);
            press("terminate");
            compare(chosen.count, 0);
            const after = row("terminate").mapToItem(panel, 0, 0);
            compare(after.y, before.y);
            compare(row("terminate").text, panel.question);
            wait(panel.confirmDelay + 50);
            press("terminate");
            compare(chosen.count, 1);
            compare(chosen.signalArguments[0][0], "terminate");
        }

        function test_terminate_forgets_when_the_pointer_goes_on() {
            press("terminate");
            verify(panel.confirming);
            const quit = row("quit");
            mouseMove(quit, quit.width / 2, quit.height / 2);
            tryVerify(() => !panel.confirming);
            press("terminate");
            verify(panel.confirming);
            panel.begin();
            verify(!panel.confirming);
        }

        function test_keyboard() {
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Return);
            compare(chosen.signalArguments[0][0], "minimize");
            chosen.clear();
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Down); // over the line
            keyClick(Qt.Key_Space);
            compare(chosen.signalArguments[0][0], "pin");
            chosen.clear();
            // Up from the first is the last; the keys too need it twice.
            panel.begin();
            keyClick(Qt.Key_Up);
            keyClick(Qt.Key_Return);
            compare(chosen.count, 0);
            verify(panel.confirming);
            wait(panel.confirmDelay + 50);
            keyClick(Qt.Key_Return);
            compare(chosen.signalArguments[0][0], "terminate");
            keyClick(Qt.Key_Escape);
            compare(dismissed.count, 1);
        }

        function test_a_click_beside_closes() {
            mouseClick(panel, 30, 300);
            compare(dismissed.count, 1);
            // Not one on the card, between the rows.
            const card = panel.card;
            mouseClick(panel, card.x + card.width / 2, card.y + 2);
            compare(dismissed.count, 1);
        }

        // The app has gone while its menu was open.
        function test_goes_with_the_app() {
            panel.app = {};
            compare(dismissed.count, 1);
        }

        function test_where_the_card_goes_data() {
            return [
                { tag: "over the dock", width: 1280, anchor: Qt.rect(620, 660, 40, 40), above: true },
                { tag: "at the left end", width: 480, anchor: Qt.rect(4, 660, 40, 40), above: true },
                { tag: "at the right end", width: 480, anchor: Qt.rect(436, 660, 40, 40), above: true },
                { tag: "under an icon at the top", width: 1280, anchor: Qt.rect(100, 60, 56, 56), above: false },
            ];
        }
        function test_where_the_card_goes(data) {
            panel.width = data.width;
            panel.anchor = data.anchor;
            laidOut();
            const card = panel.card;
            verify(card.x >= 8 && card.x + card.width <= data.width - 8, card.x + " " + card.width);
            verify(card.y >= panel.topInset && card.y + card.height <= panel.height);
            if (data.above)
                verify(card.y + card.height <= data.anchor.y);
            else
                verify(card.y >= data.anchor.y + data.anchor.height);
        }

        // More windows than fit: the card stays on the screen and scrolls to
        // what the keys choose.
        function test_many_windows() {
            const many = [];
            for (let i = 0; i < 40; ++i)
                many.push(theWindow(i + 1, "window " + i));
            panel.app = app(many);
            laidOut();
            const card = panel.card;
            verify(card.y >= panel.topInset && card.y + card.height <= 660);
            keyClick(Qt.Key_Up);
            const last = row("terminate").mapToItem(panel, 0, 0).y;
            verify(last >= card.y && last + row("terminate").height <= card.y + card.height);
        }

        // What Terminate asks is never cut short, also with the largest text
        // on the narrowest screen; a window's long title is.
        function test_the_question_is_all_there() {
            Theme.textScale = 1.5;
            panel.width = 480;
            panel.anchor = Qt.rect(220, 600, 40, 40);
            panel.app = app([theWindow(1, "a"), theWindow(2, "A title that goes on and on, far longer than any menu is wide")]);
            press("terminate");
            verify(panel.confirming);
            const asks = findChild(row("terminate"), "label");
            const title = findChild(row("window", 1), "label");
            const cut = asks.truncated, titleCut = title.truncated, width = panel.card.width;
            Theme.textScale = 1;
            verify(!cut);
            verify(titleCut);
            verify(width <= 480 - 16);
        }

        function test_rows_for_a_finger() {
            verify(row("quit").height >= 28);
            panel.touch = true;
            laidOut();
            verify(row("quit").height >= 44);
        }
    }
}
