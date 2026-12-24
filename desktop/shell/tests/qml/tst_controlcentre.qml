// Control Centre's tiles with the mouse and the keyboard: where they are
// (as on the Gallery's page), what they say, a tap or Space asks for the
// other value and the tile shows it until the source follows (or goes back
// if it does not), Tab goes through them in order, the arrow keys move the
// volume, a tap on its speaker or Space mutes, brightness only with a
// backlight, and the power buttons ask.
import QtQuick
import QtTest
import MFruit
import "../.."

Item {
    width: 480
    height: 400

    ControlCentrePanel {
        id: panel

        x: 20
        y: 20
    }

    TestCase {
        name: "ControlCentre"
        when: windowShown

        SignalSpy {
            id: wifi

            target: panel
            signalName: "wifiRequested"
        }
        SignalSpy {
            id: bluetooth

            target: panel
            signalName: "bluetoothRequested"
        }
        SignalSpy {
            id: dark

            target: panel
            signalName: "darkRequested"
        }
        SignalSpy {
            id: dnd

            target: panel
            signalName: "doNotDisturbRequested"
        }
        SignalSpy {
            id: volume

            target: panel
            signalName: "volumeMoved"
        }
        SignalSpy {
            id: mute

            target: panel
            signalName: "muteRequested"
        }
        SignalSpy {
            id: brightness

            target: panel
            signalName: "brightnessMoved"
        }
        SignalSpy {
            id: logOut

            target: panel
            signalName: "logOutRequested"
        }

        function init() {
            panel.wifiAvailable = true;
            panel.wifiEnabled = false;
            panel.wifiConnected = false;
            panel.wifiName = "";
            panel.bluetoothAvailable = true;
            panel.bluetoothPowered = true;
            panel.bluetoothConnected = 0;
            panel.dark = false;
            panel.doNotDisturb = false;
            panel.volumeAvailable = true;
            // The sources say so again: a level an arrow key moved in a
            // test before follows them.
            panel.volume = 0;
            panel.volume = 0.4;
            panel.muted = false;
            panel.brightnessAvailable = false;
            panel.brightness = 0;
            panel.brightness = 0.5;
            for (const spy of [wifi, bluetooth, dark, dnd, volume, mute, brightness, logOut])
                spy.clear();
            waitForRendering(panel);
        }

        function tile(name) {
            return findChild(panel, name);
        }

        function tap(item) {
            mouseClick(item, item.width / 2, item.height / 2);
        }

        function at(name) {
            const item = tile(name);
            return [item.x, item.y, item.width, item.height];
        }

        // Wi-Fi and Bluetooth wide on the left, the moon (Dark Mode) and the
        // bell (Do Not Disturb) beside them, then the levels as tall as both
        // rows, and the power buttons under all of it.
        function test_0_layout() {
            compare(at("wifiTile"), [0, 0, 156, 72]);
            compare(at("bluetoothTile"), [0, 84, 156, 72]);
            compare(at("darkModeTile"), [168, 0, 72, 72]);
            compare(tile("darkModeTile").glyph, "moon");
            compare(at("doNotDisturbTile"), [168, 84, 72, 72]);
            compare(tile("doNotDisturbTile").glyph, "bell");
            panel.doNotDisturb = true;
            compare(tile("doNotDisturbTile").glyph, "bellSlash");
            // No backlight: no brightness, and the panel a column narrower.
            verify(!tile("brightnessSlider").visible);
            compare(at("volumeSlider"), [252, 0, 72, 156]);
            compare(tile("volumeSlider").glyph, "speakerLow");
            compare(panel.implicitWidth, 324);
            compare(tile("logOutButton").parent.parent.y, 168);
            compare(tile("logOutButton").parent.parent.width, 324);
            panel.brightnessAvailable = true;
            verify(tile("brightnessSlider").visible);
            compare(at("brightnessSlider"), [252, 0, 72, 156]);
            compare(tile("brightnessSlider").glyph, "sun");
            compare(at("volumeSlider"), [336, 0, 72, 156]);
            compare(panel.implicitWidth, 408);
            compare(tile("logOutButton").parent.parent.width, 408);
        }

        function test_volume_mute_and_drag() {
            const slider = tile("volumeSlider");
            compare(slider.value, 0.4);
            // The speaker at the level's foot.
            mouseClick(slider, 36, 128);
            compare(mute.count, 1);
            compare(mute.signalArguments[0][0], true);
            compare(volume.count, 0);
            // The speaker shows the level, as the status bar's does.
            panel.volume = 0;
            compare(slider.glyph, "speakerSlash");
            panel.volume = 0.8;
            compare(slider.glyph, "speaker");
            panel.volume = 0.4;
            compare(slider.glyph, "speakerLow");
            panel.muted = true;
            compare(slider.glyph, "speakerSlash");
            compare(slider.value, 0);
            mouseClick(slider, 36, 128);
            compare(mute.count, 2);
            compare(mute.signalArguments[1][0], false);
            // Dragging up while muted turns the sound on at the new level.
            mouseDrag(slider, 36, 60, 0, -40);
            compare(mute.count, 3);
            compare(mute.signalArguments[2][0], false);
            verify(volume.count > 0);
            verify(volume.signalArguments[volume.count - 1][0] > 0);
            // Space mutes too.
            slider.forceActiveFocus();
            keyClick(Qt.Key_Space);
            compare(mute.count, 4);
        }

        function test_brightness_moves() {
            panel.brightnessAvailable = true;
            const slider = tile("brightnessSlider");
            compare(slider.value, 0.5);
            mouseDrag(slider, 36, 100, 0, -40);
            verify(brightness.count > 0);
            verify(brightness.signalArguments[brightness.count - 1][0] > 0.5);
            // Not being dragged: it follows the backlight.
            panel.brightness = 0.25;
            compare(slider.value, 0.25);
        }

        function test_1_what_the_tiles_say() {
            compare(tile("wifiTile").subtitle, "Off");
            panel.wifiEnabled = true;
            compare(tile("wifiTile").subtitle, "Not Connected");
            panel.wifiConnected = true;
            panel.wifiName = "mFruitNet";
            compare(tile("wifiTile").subtitle, "mFruitNet");
            verify(tile("wifiTile").checked);
            compare(tile("bluetoothTile").subtitle, "On");
            panel.bluetoothConnected = 2;
            compare(tile("bluetoothTile").subtitle, "2 device(s)");
            verify(!tile("darkModeTile").checked);
            verify(!tile("doNotDisturbTile").checked);
            compare(tile("volumeSlider").value, 0.4);
        }

        function test_2_a_tap_asks_and_the_source_follows() {
            tap(tile("wifiTile"));
            compare(wifi.count, 1);
            compare(wifi.signalArguments[0][0], true);
            // Shown as asked, then as the source says.
            verify(tile("wifiTile").checked);
            panel.wifiEnabled = true;
            verify(tile("wifiTile").checked);
            verify(!tile("wifiTile").waiting);
            // Changed elsewhere: the tile follows.
            panel.wifiEnabled = false;
            verify(!tile("wifiTile").checked);
        }

        function test_3_a_refusal_goes_back() {
            tap(tile("darkModeTile"));
            compare(dark.count, 1);
            verify(tile("darkModeTile").checked);
            // The source never follows: back after three seconds.
            tryVerify(() => !tile("darkModeTile").checked, 4000);
        }

        function test_4_keyboard() {
            panel.focusFirst();
            verify(tile("wifiTile").activeFocus);
            keyClick(Qt.Key_Space);
            compare(wifi.count, 1);
            keyClick(Qt.Key_Tab);
            verify(tile("bluetoothTile").activeFocus);
            keyClick(Qt.Key_Space);
            compare(bluetooth.count, 1);
            compare(bluetooth.signalArguments[0][0], false);
            keyClick(Qt.Key_Tab);
            keyClick(Qt.Key_Tab);
            verify(tile("doNotDisturbTile").activeFocus);
            keyClick(Qt.Key_Space);
            compare(dnd.count, 1);
            compare(dnd.signalArguments[0][0], true);
            keyClick(Qt.Key_Tab);
            verify(tile("volumeSlider").activeFocus);
            keyClick(Qt.Key_Up);
            compare(volume.count, 1);
            compare(volume.signalArguments[0][0].toFixed(2), "0.50");
            keyClick(Qt.Key_Space);
            compare(mute.count, 1);
            compare(mute.signalArguments[0][0], true);
            keyClick(Qt.Key_Tab);
            verify(tile("logOutButton").activeFocus);
            keyClick(Qt.Key_Return);
            compare(logOut.count, 1);
            keyClick(Qt.Key_Tab);
            keyClick(Qt.Key_Tab);
            keyClick(Qt.Key_Tab);
            verify(tile("wifiTile").activeFocus);
        }

        // With a backlight, brightness comes between Do Not Disturb and the
        // volume.
        function test_4_keyboard_with_brightness() {
            panel.brightnessAvailable = true;
            panel.focusFirst();
            for (let i = 0; i < 4; ++i)
                keyClick(Qt.Key_Tab);
            verify(tile("brightnessSlider").activeFocus);
            keyClick(Qt.Key_Down);
            compare(brightness.count, 1);
            compare(brightness.signalArguments[0][0].toFixed(2), "0.40");
            keyClick(Qt.Key_Tab);
            verify(tile("volumeSlider").activeFocus);
        }

        function test_5_power_buttons() {
            tap(tile("logOutButton"));
            compare(logOut.count, 1);
            panel.canLogOut = false;
            tap(tile("logOutButton"));
            compare(logOut.count, 1);
            panel.canLogOut = true;
        }

        function test_6_what_is_not_there_takes_no_taps() {
            panel.bluetoothAvailable = false;
            compare(tile("bluetoothTile").subtitle, "Unavailable");
            tap(tile("bluetoothTile"));
            compare(bluetooth.count, 0);
        }
    }
}
