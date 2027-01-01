// The button that puts the on-screen keyboard away.
import QtQuick
import QtTest
import MFruit
import "../.."

Item {
    id: root

    width: 300
    height: 200

    KeyboardHideButton {
        id: button
    }
    SignalSpy {
        id: clicks

        target: button
        signalName: "clicked"
    }

    TestCase {
        name: "KeyboardHide"
        when: windowShown

        function init() {
            clicks.clear();
        }

        function test_a_finger_fits() {
            verify(button.height >= Theme.space.touchTarget);
            verify(button.width >= Theme.space.touchTarget);
        }

        function test_a_press_asks_once() {
            mouseClick(button);
            compare(clicks.count, 1);
            const touch = touchEvent(button);
            touch.press(0, button).commit();
            touch.release(0, button).commit();
            tryCompare(clicks, "count", 2);
        }
    }
}
