// The Sound page with the mouse and the keyboard, against the tests' own
// sound server (mockSound of tst_qml.cpp): the value in the list, choosing
// an output and an input, the volume, muting, and nothing to play on.
import QtQuick
import QtTest
import MFruit
import MFruit.Settings

Item {
    id: root

    width: 760
    height: 900

    Component {
        id: settings

        SettingsView {
            anchors.fill: parent
            focus: true
        }
    }

    TestCase {
        name: "Sound"
        when: windowShown

        property SettingsView view: null

        function find(name) {
            const found = findChild(view, name);
            verify(found !== null, "no " + name);
            return found;
        }

        // Settings, opened at path.
        function start(path) {
            view = createTemporaryObject(settings, root, { startPath: path });
            verify(view !== null);
            tryCompare(view, "settled", true);
            return view.topPage;
        }

        // The page with two outputs, the headphones at 40% in use.
        function startWithOutputs() {
            mockSound.addOutput("jack", "Headphones");
            mockSound.addOutput("jbl", "JBL Flip 5", "device.api=bluez");
            mockSound.setOutput("jack");
            mockSound.setVolume("jack", 40);
            const page = start("sound");
            tryCompare(view.sound, "summary", "Headphones");
            tryVerify(() => findChild(page, "output-JBL Flip 5") !== null);
            tryVerify(() => Math.abs(find("volumeSlider").value - 0.4) < 0.01);
            return page;
        }

        function percent(value) {
            return Math.round(value * 100);
        }

        function init() {
            root.width = 760;
            if (typeof mockSound === "undefined" || mockSound === null)
                skip("needs pulseaudio and pactl");
            Theme.reduceMotion = true;
            mockSound.reset();
        }

        function cleanup() {
            Theme.reduceMotion = false;
        }

        function test_output_in_the_list_and_on_the_page() {
            root.width = 700; // one column
            mockSound.addOutput("jack", "Headphones");
            mockSound.addOutput("jbl", "JBL Flip 5", "device.api=bluez");
            mockSound.setOutput("jbl");
            start("");
            // Beside Sound in the list: where it plays.
            tryCompare(find("page-sound"), "value", "JBL Flip 5");
            mouseClick(find("page-sound"));
            tryCompare(view, "settled", true);
            tryVerify(() => findChild(view.topPage, "output-JBL Flip 5") !== null);
            verify(find("output-JBL Flip 5").checked);
            compare(find("output-JBL Flip 5").subtitle, "Bluetooth");
            verify(!find("output-Headphones").checked);
            verify(!find("noOutput").visible);
            compare(find("item-output").footer, "");
            // No microphone, and nothing to set for one.
            verify(find("noInput").visible);
            verify(!find("inputSlider").visible);
            verify(!find("inputMute").visible);
        }

        function test_choose_an_output() {
            startWithOutputs();
            mouseClick(find("output-JBL Flip 5"));
            tryCompare(view.sound, "summary", "JBL Flip 5");
            compare(mockSound.output(), "jbl");
            tryVerify(() => find("output-JBL Flip 5").checked);
            verify(!find("output-Headphones").checked);
            // The slider shows the volume of that one.
            tryCompare(find("volumeSlider"), "value", 1);
            // With the keyboard: Shift+Tab from the slider, where it starts.
            verify(find("volumeSlider").activeFocus);
            keyClick(Qt.Key_Backtab);
            verify(find("output-JBL Flip 5").activeFocus);
            keyClick(Qt.Key_Backtab);
            verify(find("output-Headphones").activeFocus);
            keyClick(Qt.Key_Space);
            tryCompare(view.sound, "summary", "Headphones");
            keyClick(Qt.Key_Tab);
            keyClick(Qt.Key_Return);
            tryCompare(view.sound, "summary", "JBL Flip 5");
            verify(find("output-JBL Flip 5").activeFocus);
        }

        function test_volume() {
            startWithOutputs();
            const slider = find("volumeSlider");
            // The keyboard starts on it.
            tryVerify(() => slider.activeFocus);
            keyClick(Qt.Key_Right);
            tryVerify(() => mockSound.volume("jack") === 45);
            tryVerify(() => percent(view.sound.volume) === 45);
            keyClick(Qt.Key_Left);
            keyClick(Qt.Key_Left);
            tryVerify(() => mockSound.volume("jack") === 35);
            // Dragged to the end.
            mousePress(slider, slider.leftPadding + 0.35 * slider.availableWidth, slider.height / 2);
            for (let i = 4; i <= 11; ++i)
                mouseMove(slider, slider.leftPadding + i / 10 * slider.availableWidth, slider.height / 2, 10);
            mouseRelease(slider, slider.leftPadding + 1.1 * slider.availableWidth, slider.height / 2);
            tryVerify(() => mockSound.volume("jack") === 100);
            compare(slider.value, 1);
            // Changed elsewhere: it follows.
            mockSound.setVolume("jack", 20);
            tryVerify(() => percent(slider.value) === 20);
            // Louder than 100%, from elsewhere: full.
            mockSound.setVolume("jack", 130);
            tryVerify(() => percent(view.sound.volume) === 130);
            compare(slider.value, 1);
            compare(mockSound.volume("jack"), 130);
        }

        function test_mute() {
            startWithOutputs();
            const mute = find("mute");
            verify(!mute.checked);
            mouseClick(mute);
            tryVerify(() => mockSound.muted("jack"));
            tryVerify(() => mute.checked);
            // Moving the volume brings the sound back.
            find("volumeSlider").forceActiveFocus();
            keyClick(Qt.Key_Right);
            tryVerify(() => !mockSound.muted("jack"));
            tryVerify(() => !mute.checked);
            tryVerify(() => mockSound.volume("jack") === 45);
            keyClick(Qt.Key_Tab);
            verify(mute.activeFocus);
            keyClick(Qt.Key_Space);
            tryVerify(() => mockSound.muted("jack"));
        }

        function test_alt_left_goes_back_from_the_slider() {
            root.width = 700; // one column
            startWithOutputs();
            tryVerify(() => find("volumeSlider").activeFocus);
            keyClick(Qt.Key_Left, Qt.AltModifier);
            tryCompare(view.navigator, "depth", 1);
            wait(100);
            compare(mockSound.volume("jack"), 40);
        }

        function test_input() {
            mockSound.addOutput("jack", "Headphones");
            mockSound.addInput("usb", "USB Microphone");
            mockSound.addInput("cam", "Camera");
            const page = start("sound/input");
            tryVerify(() => findChild(page, "input-Camera") !== null);
            verify(!find("noInput").visible);
            tryVerify(() => find("inputSlider").visible);
            mouseClick(find("input-Camera"));
            tryVerify(() => mockSound.input() === "cam");
            tryVerify(() => find("input-Camera").checked);
            verify(!find("input-USB Microphone").checked);
            find("inputSlider").forceActiveFocus();
            keyClick(Qt.Key_Left);
            tryVerify(() => mockSound.volume("cam", "source") === 95);
            mouseClick(find("inputMute"));
            tryVerify(() => mockSound.muted("cam", "source"));
            tryVerify(() => find("inputMute").checked);
            // The output is as it was.
            verify(!mockSound.muted("jack"));
            compare(mockSound.volume("jack"), 100);
        }

        function test_nothing_to_play_on() {
            root.width = 700; // one column
            start("sound");
            tryCompare(view.sound, "available", true);
            verify(find("noOutput").visible);
            compare(find("page-sound").value, "");
            verify(!find("volumeSlider").enabled);
            verify(!find("mute").enabled);
            // Escape still leaves the page.
            keyClick(Qt.Key_Escape);
            tryCompare(view.navigator, "depth", 1);
        }

        function test_no_sound_server() {
            mockSound.stop();
            start("sound");
            wait(100);
            verify(!view.sound.available);
            compare(find("item-output").footer,
                    "The sound service is not running, so Settings cannot change the sound.");
            verify(find("noOutput").visible);
            verify(!find("volumeSlider").enabled);
            verify(mockSound.start());
            tryCompare(view.sound, "available", true);
            compare(find("item-output").footer, "");
        }

        function test_output_that_has_gone() {
            startWithOutputs();
            find("output-Headphones").forceActiveFocus();
            view.sound.chooseOutput("gone");
            const alert = find("messageAlert");
            tryCompare(alert, "opened", true);
            compare(alert.message, "The sound could not be switched. The device may have been unplugged.");
            keyClick(Qt.Key_Escape);
            tryCompare(alert, "opened", false);
            // The keyboard is where it was.
            tryCompare(alert, "visible", false);
            verify(find("output-Headphones").activeFocus);
            compare(view.navigator.depth, 2);
            compare(view.sound.summary, "Headphones");
        }
    }
}
