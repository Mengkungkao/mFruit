// The three buttons that holding the computer's button brings up: they fit on
// every screen, a tap on one asks for it and for nothing else, and a tap
// beside them, Escape and a stray Enter do no harm.
import QtQuick
import QtTest
import MFruit
import "../.."

Item {
    id: stage

    width: 1920
    height: 1080

    PowerChoices {
        id: choices

        width: 480
        height: 640
    }

    TestCase {
        name: "PowerChoices"
        when: windowShown

        SignalSpy { id: logOut; target: choices; signalName: "logOutRequested" }
        SignalSpy { id: restart; target: choices; signalName: "restartRequested" }
        SignalSpy { id: shutDown; target: choices; signalName: "shutDownRequested" }
        SignalSpy { id: cancelled; target: choices; signalName: "cancelled" }

        readonly property var names: ["holdLogOut", "holdRestart", "holdShutDown"]

        function counts() {
            return [logOut.count, restart.count, shutDown.count, cancelled.count];
        }
        function init() {
            choices.width = 480;
            choices.height = 640;
            choices.canLogOut = choices.canReboot = choices.canPowerOff = true;
            choices.shown = true;
            choices.focusFirst();
            tryCompare(choices, "settled", true);
            for (const spy of [logOut, restart, shutDown, cancelled])
                spy.clear();
        }
        function cleanup() {
            choices.shown = false;
            tryCompare(choices, "visible", false);
        }

        function test_they_fit_data() {
            return [{ tag: "HAT upright", w: 480, h: 640 }, { tag: "HAT lying", w: 640, h: 480 },
                    { tag: "HAT upright, at 150%", w: 320, h: 427 }, { tag: "monitor", w: 1920, h: 1080 }];
        }
        function test_they_fit(data) {
            choices.width = data.w;
            choices.height = data.h;
            // The row is laid out with the next picture.
            waitForRendering(choices);
            let before = 0;
            for (const name of names) {
                const item = findChild(choices, name);
                const at = item.mapToItem(choices, 0, 0);
                verify(at.x >= before + 8, name + " at " + at.x);
                verify(at.y > 0 && at.y + item.height < data.h, name);
                verify(item.width >= 64, name);
                before = at.x + item.width;
            }
            verify(before <= data.w - 8);
            // In the middle.
            const first = findChild(choices, names[0]).mapToItem(choices, 0, 0).x;
            verify(Math.abs(first - (data.w - before)) <= 1);
        }

        function test_a_tap_asks_for_one() {
            mouseClick(findChild(choices, "holdLogOut"));
            compare(counts(), [1, 0, 0, 0]);
            mouseClick(findChild(choices, "holdRestart"));
            compare(counts(), [1, 1, 0, 0]);
            mouseClick(findChild(choices, "holdShutDown"));
            compare(counts(), [1, 1, 1, 0]);
        }

        function test_beside_them_cancels() {
            mouseClick(choices, 20, 20);
            compare(counts(), [0, 0, 0, 1]);
            keyClick(Qt.Key_Escape);
            compare(counts(), [0, 0, 0, 2]);
        }

        function test_the_keyboard() {
            // On none of them at first.
            keyClick(Qt.Key_Return);
            keyClick(Qt.Key_Space);
            compare(counts(), [0, 0, 0, 0]);
            findChild(choices, "holdLogOut").forceActiveFocus();
            keyClick(Qt.Key_Tab);
            keyClick(Qt.Key_Return);
            compare(counts(), [0, 1, 0, 0]);
        }

        function test_what_is_not_allowed() {
            choices.canPowerOff = false;
            mouseClick(findChild(choices, "holdShutDown"));
            compare(shutDown.count, 0);
        }

        // Gone, it takes nothing.
        function test_gone() {
            choices.shown = false;
            mouseClick(choices, 240, 320);
            compare(counts(), [0, 0, 0, 0]);
            tryCompare(choices, "visible", false);
        }
    }
}
