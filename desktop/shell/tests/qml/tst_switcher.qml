// The app switcher's cards with the keyboard and the mouse: the apps' names
// from their desktop files, Tab and the arrows move the choice round,
// letting go of Alt, Enter or a tap choose, Escape cancels, and Q, the close
// button or a swipe up close the chosen window.
import QtQuick
import QtTest
import MFruit
import "../.."

Item {
    width: 800
    height: 500

    SwitcherPanel {
        id: panel

        anchors.fill: parent
        shown: true
    }

    TestCase {
        name: "Switcher"
        when: windowShown

        SignalSpy {
            id: chosen

            target: panel
            signalName: "chosen"
        }
        SignalSpy {
            id: closing

            target: panel
            signalName: "closeRequested"
        }
        SignalSpy {
            id: cancelled

            target: panel
            signalName: "cancelled"
        }

        function init() {
            panel.windows = [{ id: 11, appId: "alder", title: "main.py", activated: true },
                             { id: 12, appId: "birch", title: "Holiday photos", activated: false },
                             { id: 13, appId: "org.example.Unknown", title: "Something", activated: false }];
            panel.current = 1;
            panel.choosesOnAltRelease = true;
            panel.forceActiveFocus();
            chosen.clear();
            closing.clear();
            cancelled.clear();
            waitForRendering(panel);
        }

        function card(index) {
            const cards = findChild(panel, "switcherCards");
            return cards.itemAtIndex(index);
        }

        function test_1_names_from_the_apps() {
            compare(panel.count, 3);
            compare(card(0).entry.name, "Alder");
            compare(card(1).entry.name, "Birch");
            // No desktop file: the app ID.
            compare(card(2).entry.name, undefined);
            verify(card(1).isCurrent);
        }

        function test_2_steps_go_round() {
            panel.step(1);
            compare(panel.current, 2);
            panel.step(1);
            compare(panel.current, 0);
            panel.step(-1);
            compare(panel.current, 2);
        }

        // Holding Tab repeats 20 to 25 times a second: the choice moves on
        // at a pace the eye can follow. Presses of their own all count.
        function test_2_holding_moves_at_a_steady_pace() {
            panel.current = 0;
            let moves = 0;
            const count = () => moves++;
            panel.currentChanged.connect(count);
            panel.turn(1, 1000);
            compare(panel.current, 1);
            for (let at = 1600; at < 2600; at += 40) // the first repeat comes after a pause
                panel.turn(1, at);
            verify(moves >= 5 && moves <= 7, moves); // the press, and one each 200 ms
            moves = 0;
            for (let at = 5000; at < 6000; at += 125) // quick presses
                panel.turn(1, at);
            compare(moves, 8);
            moves = 0;
            panel.turn(-1, 6020); // turning back counts at once
            compare(moves, 1);
            panel.currentChanged.disconnect(count);
        }

        function test_2_a_held_key_on_the_cards() {
            panel.current = 0;
            for (let i = 0; i < 10; i++)
                panel.turn(1, 9000 + i * 40);
            compare(panel.current, 2); // at 9000 and 9200
        }

        function test_3_keys() {
            keyClick(Qt.Key_Tab);
            compare(panel.current, 2);
            keyClick(Qt.Key_Left);
            keyClick(Qt.Key_Left);
            compare(panel.current, 0);
            keyClick(Qt.Key_Return);
            compare(chosen.count, 1);
            compare(chosen.signalArguments[0][0], 11);
            keyClick(Qt.Key_Escape);
            compare(cancelled.count, 1);
        }

        function test_4_letting_go_of_alt_chooses() {
            keyPress(Qt.Key_Alt);
            compare(chosen.count, 0);
            keyRelease(Qt.Key_Alt);
            compare(chosen.count, 1);
            compare(chosen.signalArguments[0][0], 12);
        }

        function test_4b_opened_without_alt_it_stays() {
            // Super+Tab: letting go of Alt does nothing, Return chooses.
            panel.choosesOnAltRelease = false;
            keyPress(Qt.Key_Alt);
            keyRelease(Qt.Key_Alt);
            compare(chosen.count, 0);
            keyClick(Qt.Key_Return);
            compare(chosen.count, 1);
            compare(chosen.signalArguments[0][0], 12);
        }

        function test_5_a_tap_chooses() {
            const c = card(2);
            mouseClick(c, c.width / 2, c.height / 2);
            compare(panel.current, 2);
            compare(chosen.count, 1);
            compare(chosen.signalArguments[0][0], 13);
        }

        function test_6_close_the_chosen_window() {
            keyClick(Qt.Key_Q);
            compare(closing.count, 1);
            compare(closing.signalArguments[0][0], 12);
            const button = findChild(card(1), "closeButton");
            verify(button.visible);
            mouseClick(button, button.width / 2, button.height / 2);
            compare(closing.count, 2);
            compare(closing.signalArguments[1][0], 12);
            // Only the chosen card has one.
            verify(!findChild(card(0), "closeButton").visible);
            compare(chosen.count, 0);
        }

        function test_7_swipe_up_closes() {
            const c = card(0);
            mouseDrag(c, c.width / 2, c.height / 2, 0, -120);
            compare(closing.count, 1);
            compare(closing.signalArguments[0][0], 11);
            // A short one does not.
            mouseDrag(c, c.width / 2, c.height / 2, 0, -20);
            compare(closing.count, 1);
        }

        function test_8_a_tap_beside_the_cards_cancels() {
            mouseClick(panel, 10, 10);
            compare(cancelled.count, 1);
            compare(chosen.count, 0);
        }
    }
}
