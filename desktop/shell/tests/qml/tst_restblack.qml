// The black of Rest: how long it takes to come and to go.
import QtQuick
import QtTest
import MFruit
import "../.."

TestCase {
    id: root

    name: "RestBlack"
    when: windowShown
    width: 200
    height: 200
    visible: true

    property bool dark: false
    property int fadeTime: 1500

    RestBlack {
        id: black

        anchors.fill: parent
        dark: root.dark
        fadeTime: root.fadeTime
    }

    function cleanup() {
        dark = false;
        tryCompare(black, "opacity", 0);
    }

    // The desktop is there at once, not after as long as it took to go.
    function test_back_is_short() {
        compare(black.opacity, 0);
        dark = true;
        tryCompare(black, "opacity", 1, fadeTime + 1000);
        dark = false;
        tryCompare(black, "opacity", 0, Theme.motion.medium + 400);
    }

    function test_there_takes_its_time() {
        // After a way back, whose time was another.
        dark = true;
        tryCompare(black, "opacity", 1, fadeTime + 1000);
        dark = false;
        tryCompare(black, "opacity", 0);
        dark = true;
        wait(Theme.motion.medium + 300);
        verify(black.opacity < 0.9, black.opacity);
        tryCompare(black, "opacity", 1, fadeTime + 1000);
    }

    // Somebody comes back while it fades: from where it is.
    function test_back_half_way() {
        dark = true;
        tryVerify(() => black.opacity > 0.3);
        dark = false;
        verify(black.opacity > 0.2 && black.opacity < 1, black.opacity);
        tryCompare(black, "opacity", 0, Theme.motion.medium + 400);
    }
}
