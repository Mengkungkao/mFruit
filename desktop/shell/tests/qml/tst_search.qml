// Search with the keyboard and the mouse: typing finds apps, Enter starts
// the first (or the one chosen with the arrows), Escape closes, a tap beside
// the card closes, a tap on a result starts it.
import QtQuick
import QtTest
import MFruit
import "../.."

// TestCase draws nothing (it is not visible): the item under test is beside it.
Item {
    width: 600
    height: 500

    SearchPanel {
        id: panel

        anchors.fill: parent
    }

    TestCase {
        name: "Search"
        when: windowShown

        SignalSpy {
            id: launched

            target: panel
            signalName: "launched"
        }

        SignalSpy {
            id: closing

            target: panel
            signalName: "closeRequested"
        }

        function init() {
            panel.reset();
            launched.clear();
            closing.clear();
        }

        function type(text) {
            for (const c of text)
                keyClick(c);
        }

        function test_1_type_and_enter() {
            type("ce");
            compare(panel.text, "ce");
            compare(panel.count, 1);
            keyClick(Qt.Key_Return);
            compare(launched.count, 1);
            compare(launched.signalArguments[0][0], "cedar.desktop");
        }

        function test_2_arrows_choose() {
            // "a" begins Alder; it is in Oak's, Cedar's, Hazel's and Maple's names.
            type("a");
            compare(panel.count, 5);
            keyClick(Qt.Key_Down);
            compare(panel.current, 1);
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Up);
            keyClick(Qt.Key_Return);
            compare(launched.signalArguments[0][0], "oak.desktop");
        }

        function test_3_categories_count() {
            type("graphics");
            compare(panel.count, 2);
        }

        function test_4_escape_closes() {
            type("x");
            keyClick(Qt.Key_Escape);
            compare(closing.count, 1);
            compare(panel.text, "");
        }

        function test_5_nothing_found() {
            type("zzz");
            compare(panel.count, 0);
            keyClick(Qt.Key_Return);
            compare(launched.count, 0);
        }

        function test_6_taps() {
            type("ma");
            compare(panel.count, 1);
            const field = findChild(panel, "searchField");
            // The result, under the field.
            mouseClick(panel, field.mapToItem(panel, 0, 0).x + 60, field.mapToItem(panel, 0, 0).y + field.height + 30);
            compare(launched.signalArguments[0][0], "maple.desktop");
            compare(closing.count, 0);
            mouseClick(panel, 10, panel.height - 10);
            compare(closing.count, 1);
        }
    }
}
