// The status bar's menus: the card under its icon and kept on the screen;
// Wi-Fi's switch, network and wired row; Bluetooth's switch and devices;
// Sound's slider and mute; Battery's charge; switches that follow their
// source while the menu shows; the keyboard inside the card.
import QtQuick
import QtTest
import MFruit
import "../.."

Item {
    id: root

    width: 1280
    height: 720

    // As SoundDevices, with the one in use marked.
    ListModel {
        id: outputs

        ListElement { device: "hdmi"; name: "ARZOPA"; detail: "HDMI"; current: true }
        ListElement { device: "jbl"; name: "JBL Flip 5"; detail: "Bluetooth"; current: false }
    }
    ListModel {
        id: inputs
    }

    StatusMenuPanel {
        id: panel

        width: root.width
        height: root.height
        screenWidth: root.width
        barHeight: 32
        textSize: 13
        kind: "wifi"
        anchor: Qt.rect(1000, 0, 30, 32)
        wifiAvailable: true
        wifiEnabled: true
        networkKind: "wifi"
        wifiName: "mFruitNet"
        wifiStrength: 72
        bluetoothAvailable: true
        bluetoothPowered: true
        bluetoothNames: ["Keyboard", "Mouse"]
        volumeAvailable: true
        volume: 0.4
        outputs: outputs
        inputs: inputs
        hasBattery: true
        batteryPercentage: 15
        batteryLow: true
    }

    TestCase {
        name: "StatusMenu"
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
            id: output

            target: panel
            signalName: "outputChosen"
        }
        SignalSpy {
            id: input

            target: panel
            signalName: "inputChosen"
        }

        // The outputs, and the microphones when there are any.
        function test_choose_the_output_and_the_microphone() {
            output.clear();
            input.clear();
            panel.kind = "sound";
            wait(0);
            verify(item("output-ARZOPA").checked);
            click("output-JBL Flip 5");
            compare(output.count, 1);
            compare(output.signalArguments[0][0], "jbl");
            verify(!item("inputHeader").visible);
            const card = item("menuCard");
            const height = card.height;
            inputs.append({ device: "usb", name: "USB Mic", detail: "USB", current: false });
            wait(0);
            verify(item("inputHeader").visible);
            // The card is laid out with the next picture, not at once.
            tryVerify(() => card.height > height);
            click("input-USB Mic");
            compare(input.signalArguments[0][0], "usb");
            // On a small screen the card ends above its edge, and scrolls.
            panel.height = 300;
            tryVerify(() => card.y + card.height <= 300 - 8);
            item("input-USB Mic").forceActiveFocus();
            tryVerify(() => item("input-USB Mic").mapToItem(panel, 0, 0).y < 300 - 8 - 44);
            panel.height = root.height;
            inputs.clear();
            // Not in the other menus.
            panel.kind = "battery";
            wait(0);
            verify(!item("output-ARZOPA").visible);
        }

        function item(name) {
            const found = findChild(panel, name);
            verify(found, name);
            return found;
        }
        function click(name) {
            const it = item(name);
            mouseClick(it, it.width / 2, it.height / 2);
        }

        function init() {
            // What a test that failed left.
            inputs.clear();
            panel.height = root.height;
            panel.muted = false;
            panel.screenWidth = root.width;
            panel.kind = "wifi";
            panel.anchor = Qt.rect(1000, 0, 30, 32);
            // Each from the other value, so the switches take it again.
            panel.wifiEnabled = false;
            panel.wifiEnabled = true;
            panel.networkKind = "wifi";
            panel.bluetoothPowered = false;
            panel.bluetoothPowered = true;
            panel.bluetoothNames = ["Keyboard", "Mouse"];
            panel.muted = false;
            panel.volume = 0;
            panel.volume = 0.4;
            panel.charging = false;
            wifi.clear();
            bluetooth.clear();
            volume.clear();
            mute.clear();
            wait(0);
        }

        function test_card_geometry() {
            const card = item("menuCard");
            compare(card.width, 280);
            compare(card.y, 32 + 4);
            compare(card.x + card.width, 1030);
            panel.textSize = 16;
            wait(0);
            compare(card.width, Math.round(280 * 16 / 13));
            panel.textSize = 13;
        }

        function test_card_kept_on_screen() {
            const card = item("menuCard");
            panel.screenWidth = 800;
            panel.kind = "battery";
            panel.anchor = Qt.rect(780, 0, 20, 32);
            wait(0);
            verify(card.x + card.width <= 800 - 8, card.x + card.width);
            panel.anchor = Qt.rect(0, 0, 20, 32);
            wait(0);
            verify(card.x >= 8, card.x);
        }

        function test_wifi() {
            compare(item("wifiNetwork").text, "mFruitNet");
            verify(item("wifiNetwork").visible);
            verify(!item("ethernetRow").visible);
            click("wifiToggle");
            compare(wifi.count, 1);
            compare(wifi.signalArguments[0][0], false);
            panel.wifiEnabled = true;
            panel.networkKind = "none";
            wait(0);
            compare(item("wifiNetwork").text, "Not connected");
            panel.networkKind = "ethernet";
            wait(0);
            verify(item("ethernetRow").visible);
            compare(item("ethernetRow").value, "Connected");
        }

        function test_toggle_follows_source() {
            verify(item("wifiToggle").checked);
            panel.wifiEnabled = false;
            wait(0);
            verify(!item("wifiToggle").checked);
            verify(!item("wifiNetwork").visible);
            panel.wifiEnabled = true;
            wait(0);
            verify(item("wifiToggle").checked);
        }

        function test_bluetooth() {
            panel.kind = "bluetooth";
            wait(0);
            compare(item("bluetoothDevice0").text, "Keyboard");
            compare(item("bluetoothDevice1").text, "Mouse");
            verify(!item("noDevices").visible);
            panel.bluetoothNames = [];
            wait(0);
            verify(item("noDevices").visible);
            click("bluetoothToggle");
            compare(bluetooth.count, 1);
            compare(bluetooth.signalArguments[0][0], false);
        }

        function test_sound() {
            panel.kind = "sound";
            wait(0);
            const slider = item("volumeSlider");
            slider.forceActiveFocus();
            keyClick(Qt.Key_Right);
            verify(volume.count >= 1);
            compare(mute.count, 0);
            panel.muted = true;
            wait(0);
            keyClick(Qt.Key_Right);
            keyClick(Qt.Key_Right);
            compare(mute.count, 1, "the first move while muted asks for the sound back, once");
            compare(mute.signalArguments[0][0], false);
            panel.muted = false;
            mute.clear();
            click("muteToggle");
            compare(mute.count, 1);
            compare(mute.signalArguments[0][0], true);
        }

        function test_battery() {
            panel.kind = "battery";
            wait(0);
            compare(item("batteryText").text, "15%");
            compare(item("batteryState").text, "On battery");
            verify(item("batteryLowText").visible);
            panel.charging = true;
            wait(0);
            compare(item("batteryState").text, "Charging");
        }

        function test_keyboard_in_card() {
            panel.kind = "wifi";
            wait(0);
            panel.focusFirst();
            verify(item("wifiToggle").activeFocus);
            keyClick(Qt.Key_Space);
            compare(wifi.count, 1);
            // Sound has two: Tab goes from the volume to Mute.
            panel.kind = "sound";
            wait(0);
            panel.focusFirst();
            verify(item("volumeSlider").activeFocus);
            keyClick(Qt.Key_Tab);
            verify(item("muteToggle").activeFocus);
        }
    }
}
