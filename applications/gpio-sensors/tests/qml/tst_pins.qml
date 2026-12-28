// The header and its pins, with the keyboard and the mouse.
import QtQuick
import MFruit
import MFruit.Gpio

Item {
    id: root

    width: 860
    height: 720

    GpioTest {
        name: "Pins"

        function test_a_moment_to_start() {
            open(root, "pins", false);
            verify(find("starting").visible);
            verify(!find("pinsPage").visible);
            tryVerify(() => testBench.helper.starts() === 1);
            say({ event: "ready" });
            tryVerify(() => find("pinsPage").visible);
            verify(!find("starting").visible);
        }

        function test_a_board_it_does_not_know() {
            mockBoard.setKnown(false);
            open(root);
            tryVerify(() => find("message").visible);
            verify(find("message").text.includes("does not know"));
            verify(!find("pinsPage").visible);
        }

        function test_a_helper_that_does_not_work() {
            open(root, "pins", false);
            tryVerify(() => testBench.helper.starts() === 1);
            say({ event: "failed", detail: "ImportError: no gpiozero" });
            tryVerify(() => find("message").visible);
            verify(find("message").detail.includes("no gpiozero"));
        }

        function test_the_desktops_look() {
            testBench.setLook(true, "purple");
            start(root);
            compare(Theme.dark, true);
            compare(String(Theme.accent), "purple");
        }

        // Pins are looked at only while someone sees them.
        function test_looks_only_while_shown() {
            start(root);
            compare(view.bench.watching, true);
            view.page = "sensors";
            compare(view.bench.watching, false);
            view.page = "pins";
            compare(view.bench.watching, true);
            view.visible = false;
            compare(view.bench.watching, false);
        }

        function test_the_header() {
            start(root);
            // Two columns: 1 and 3 under each other, 2 beside 1.
            const one = find("pin1"), two = find("pin2"), three = find("pin3");
            compare(one.x, three.x);
            verify(two.x > one.x);
            compare(one.y, two.y);
            verify(three.y > one.y);
            verify(shown("choosePin"));
            verify(!shown("pinDetail"));
            // Every pin says what it is without its colour.
            compare(find("pin11").Accessible.name, "Pin 11, GPIO17, off");
            compare(find("pin3").Accessible.name, "Pin 3, GPIO2, in use");
            compare(find("pin6").Accessible.name, "Pin 6, GND");
            look(17, { level: 1 });
            compare(find("pin11").Accessible.name, "Pin 11, GPIO17, on");
        }

        function test_what_is_not_to_be_used_data() {
            return [
                { tag: "3V3", number: 1, words: "3.3 volts" },
                { tag: "5V", number: 2, words: "5 volts" },
                { tag: "GND", number: 6, words: "Ground" },
                { tag: "I2C", number: 3, words: "I2C" },
                { tag: "serial", number: 8, words: "serial port" },
                { tag: "HAT", number: 10, words: "HAT" }
            ];
        }
        function test_what_is_not_to_be_used(data) {
            start(root);
            click("pin" + data.number);
            compare(view.bench.selected, data.number);
            verify(find("explanation").visible);
            verify(find("explanation").text.includes(data.words), find("explanation").text);
            verify(!shown("useAs"));
            verify(!shown("programCard"));
        }

        function test_a_pin_another_program_has() {
            start(root);
            click("pin11");
            verify(shown("useAs"));
            look(17, { level: 1, mode: "output", user: "lg" });
            verify(!shown("useAs"));
            verify(find("explanation").text.includes("Another program"));
            look(17, {});
            verify(shown("useAs"));
        }

        function test_an_output() {
            start(root);
            click("pin11");
            compare(find("pinTitle").text, "GPIO17");
            compare(find("useAs").currentIndex, 0);
            choose("useAs", 1);
            // Off at first.
            compare(told(), ["output 17 false"]);
            tryVerify(() => shown("onRow"));
            compare(find("onRow").checked, false);
            click("onRow");
            compare(told(), ["output 17 true"]);
            tryCompare(find("onRow"), "checked", true);
            tryCompare(find("programText"), "text", "# output on GPIO17");
            click("blinkRow");
            compare(told(), ["blink 17 0.5 0.5"]);
            tryVerify(() => shown("speed"));
            compare(find("onRow").enabled, false);
            compare(find("speed").currentIndex, 1);
            choose("speed", 2);
            compare(told(), ["blink 17 0.25 0.25"]);
            click("blinkRow");
            compare(told(), ["output 17 false"]);
            tryVerify(() => !shown("speed"));
            choose("useAs", 0);
            compare(told(), ["release 17"]);
            tryVerify(() => !shown("onRow"));
            // Its program can still be taken along.
            verify(shown("programCard"));
        }

        function test_pwm() {
            start(root);
            click("pin12");
            choose("useAs", 2);
            compare(told(), ["pwm 18 0"]);
            tryVerify(() => shown("brightness"));
            const slider = find("brightness");
            mouseClick(slider, slider.width / 2, slider.height / 2);
            tryCompare(view.bench.pin, "as", "pwm");
            const last = told().pop();
            verify(/^pwm 18 0\.(49|5)/.test(last), last);
            tryVerify(() => /^(49|50|51)%$/.test(find("brightnessValue").text));
        }

        function test_an_input() {
            start(root);
            click("pin7");
            choose("useAs", 3);
            // As GPIO Zero's Button has it: to ground, with the pull-up.
            compare(told(), ["input 4 \"up\""]);
            tryVerify(() => shown("reads"));
            look(4, { level: 1 });
            compare(find("reads").value, "High (1)");
            look(4, { level: 0 });
            compare(find("reads").value, "Low (0)");
            choose("pull", 1);
            compare(told(), ["input 4 \"down\""]);
            tryCompare(find("pull"), "currentIndex", 1);
        }

        // It goes back to what the pin is.
        function test_a_pin_that_is_refused() {
            open(root, "pins", false);
            tryVerify(() => testBench.helper.starts() === 1);
            say({ event: "ready" });
            look(17, {});
            tryVerify(() => find("pinsPage").visible);
            waitForRendering(view);
            click("pin11");
            choose("useAs", 1);
            compare(find("useAs").currentIndex, 1);
            verify(!shown("notice"));
            say({ event: "refused", gpio: 17, why: "busy" });
            compare(find("useAs").currentIndex, 0);
            verify(shown("notice"));
            compare(find("noticeText").text, "Another program uses GPIO17.");
        }

        // Each pin keeps what it does while another is shown.
        function test_two_pins() {
            start(root);
            click("pin11");
            choose("useAs", 1);
            tryVerify(() => shown("onRow"));
            click("onRow");
            tryCompare(find("onRow"), "checked", true);
            click("pin12");
            compare(find("useAs").currentIndex, 0);
            verify(!shown("onRow"));
            click("pin11");
            compare(find("useAs").currentIndex, 1);
            compare(find("onRow").checked, true);
            compare(find("pin11").Accessible.name, "Pin 11, GPIO17, off, used here");
        }

        function test_the_program() {
            start(root);
            click("pin11");
            verify(!shown("programCard"));
            choose("useAs", 1);
            tryVerify(() => shown("programCard"));
            compare(find("programFile").text, "output_gpio17.py");
            click("copyButton");
            compare(testBench.clipboard(), "# output on GPIO17\n");
            compare(find("copyButton").text, "Copied");
            told();
            click("thonnyButton");
            compare(told(), ["release 17"]);
            tryVerify(() => mockCore.launched().length === 1);
            verify(mockCore.launched()[0].startsWith("org.thonny.Thonny.desktop file:"));
            // The pin is free for the program now.
            tryCompare(find("useAs"), "currentIndex", 0);
        }

        function test_thonny_that_is_not_there() {
            start(root);
            click("pin11");
            choose("useAs", 1);
            tryVerify(() => shown("programCard"));
            mockCore.reset("NoSuchApp");
            click("thonnyButton");
            tryVerify(() => shown("notice"));
            verify(find("noticeText").text.includes("mFruit Store"));
        }

        function test_the_keyboard() {
            start(root);
            // The header has it at the start.
            tryCompare(find("header"), "activeFocus", true);
            keyClick(Qt.Key_Down);
            compare(view.bench.selected, 1);
            keyClick(Qt.Key_Down);
            compare(view.bench.selected, 3);
            keyClick(Qt.Key_Right);
            compare(view.bench.selected, 4);
            keyClick(Qt.Key_Right);
            compare(view.bench.selected, 4);
            keyClick(Qt.Key_Up);
            compare(view.bench.selected, 2);
            keyClick(Qt.Key_Up);
            compare(view.bench.selected, 2);
            keyClick(Qt.Key_Left);
            compare(view.bench.selected, 1);
            keyClick(Qt.Key_End);
            compare(view.bench.selected, 12);
            keyClick(Qt.Key_Down);
            compare(view.bench.selected, 12);
        }

        // An LED on, without the mouse.
        function test_an_output_with_the_keyboard() {
            start(root);
            for (let i = 0; i < 6; ++i)
                keyClick(Qt.Key_Down);
            compare(view.bench.selected, 11);
            keyClick(Qt.Key_Tab);
            compare(find("useAs").activeFocus, true);
            keyClick(Qt.Key_Right);
            compare(told(), ["output 17 false"]);
            tryVerify(() => shown("onRow"));
            keyClick(Qt.Key_Tab);
            compare(find("onRow").activeFocus, true);
            keyClick(Qt.Key_Space);
            compare(told(), ["output 17 true"]);
            keyClick(Qt.Key_Tab);
            keyClick(Qt.Key_Space);
            compare(told(), ["blink 17 0.5 0.5"]);
        }
    }

    Item {
        id: narrow

        width: 380
        height: 300
    }

    // A small window has the pin's page under the header, and goes to it.
    GpioTest {
        name: "NarrowPins"

        function test_goes_to_the_pin() {
            start(narrow);
            const flick = find("pinsFlick");
            verify(flick.contentHeight > flick.height);
            compare(flick.contentY, 0);
            click("pin1");
            tryVerify(() => {
                const y = find("pinTitle").mapToItem(view, 0, 0).y;
                return y >= 0 && y < view.height - 100;
            });
            flick.contentY = 0;
            click("pin7");
            const width = find("useAs").width;
            verify(width > 250 && width <= 380, width);
            tryVerify(() => find("useAs").mapToItem(view, 0, 0).y < view.height - 50);
        }
    }
}
