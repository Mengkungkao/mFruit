// Control Centre's tiles with the mouse and the keyboard: what they say,
// a tap or Space asks for the other value and the tile shows it until the
// source follows (or goes back if it does not), Tab goes through them in
// order, the arrow keys move the volume, and the power buttons ask.
import QtQuick
import QtTest
import MFruit
import "../.."

Item {
    width: 400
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
            panel.volume = 0.4;
            panel.muted = false;
            for (const spy of [wifi, bluetooth, dark, dnd, volume, mute, logOut])
                spy.clear();
            waitForRendering(panel);
        }

        function tile(name) {
            return findChild(panel, name);
        }

        function tap(item) {
            mouseClick(item, item.width / 2, item.height / 2);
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
            compare(tile("darkModeTile").subtitle, "Off");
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
            keyClick(Qt.Key_Right);
            compare(volume.count, 1);
            compare(volume.signalArguments[0][0].toFixed(2), "0.45");
            keyClick(Qt.Key_Tab);
            verify(tile("muteTile").activeFocus);
            keyClick(Qt.Key_Space);
            compare(mute.count, 1);
            compare(mute.signalArguments[0][0], true);
            keyClick(Qt.Key_Tab);
            verify(tile("logOutButton").activeFocus);
            keyClick(Qt.Key_Return);
            compare(logOut.count, 1);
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
