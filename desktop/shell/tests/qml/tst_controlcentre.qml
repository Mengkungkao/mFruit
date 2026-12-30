// Control Centre's tiles with the mouse and the keyboard: where they are
// (as on the Gallery's page), what they say, a tap or Space asks for the
// other value and the tile shows it until the source follows (or goes back
// if it does not), Tab goes through them in order, the outputs and the
// microphones to choose from open under their tiles, the arrow keys move the
// volume, a tap on its speaker or Space mutes, brightness only with a
// backlight, and the power buttons ask.
import QtQuick
import QtTest
import MFruit
import "../.."

Item {
    width: 480
    height: 800

    // As SoundDevices, with the one in use marked.
    ListModel {
        id: outputs
    }
    ListModel {
        id: inputs
    }

    ControlCentrePanel {
        id: panel

        x: 20
        y: 20
        outputs: outputs
        inputs: inputs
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
        SignalSpy {
            id: lock

            target: panel
            signalName: "lockRequested"
        }
        SignalSpy {
            id: rest

            target: panel
            signalName: "restRequested"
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
        SignalSpy {
            id: arrangement

            target: panel
            signalName: "arrangementChosen"
        }

        // As Displays.arrangements has them, with a monitor and a TV.
        function screens(current, possible) {
            return [["extend", "Extend"], ["duplicate", "Duplicate"], ["only:HDMI-A-1", "ARZOPA Only"],
                    ["only:HDMI-A-2", "TV Only"]].map(([value, text]) => ({
                value: value, text: text, detail: "", current: value === current,
                possible: value !== "duplicate" || (possible ?? true) }));
        }

        function init() {
            panel.reset();
            panel.maxHeight = 700;
            outputs.clear();
            outputs.append({ device: "hdmi", name: "ARZOPA", detail: "HDMI", current: true });
            outputs.append({ device: "jbl", name: "JBL Flip 5", detail: "Bluetooth", current: false });
            inputs.clear();
            inputs.append({ device: "usb", name: "AB13X Headset Adapter", detail: "USB", current: true });
            panel.arrangements = [];
            panel.canRest = false;
            panel.canLock = false;
            panel.soundAvailable = true;
            panel.outputName = "ARZOPA";
            panel.inputName = "AB13X Headset Adapter";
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
            for (const spy of [wifi, bluetooth, dark, dnd, volume, mute, brightness, logOut, lock, rest, output, input, arrangement])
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
        // rows, the output and the microphone side by side under them, and the
        // power buttons under all of it.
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
            compare(at("outputTile"), [0, 168, 156, 72]);
            compare(at("inputTile"), [168, 168, 156, 72]);
            verify(!tile("soundList").visible);
            compare(tile("logOutButton").parent.parent.y, 252);
            compare(tile("logOutButton").parent.parent.width, 324);
            panel.brightnessAvailable = true;
            verify(tile("brightnessSlider").visible);
            compare(at("brightnessSlider"), [252, 0, 72, 156]);
            compare(tile("brightnessSlider").glyph, "sun");
            compare(at("volumeSlider"), [336, 0, 72, 156]);
            compare(panel.implicitWidth, 408);
            compare(at("outputTile"), [0, 168, 198, 72]);
            compare(at("inputTile"), [210, 168, 198, 72]);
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
            verify(tile("outputTile").activeFocus);
            keyClick(Qt.Key_Tab);
            verify(tile("inputTile").activeFocus);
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

        // Only where a monitor can turn off; above the others, which ask.
        function test_rest() {
            verify(!tile("restButton").visible);
            compare(power().height, 52);
            panel.canRest = true;
            const button = tile("restButton");
            verify(button.visible);
            compare(power().height, 104);
            compare(button.width, power().width);
            compare(button.mapToItem(power(), 0, 0).y, 0);
            compare(tile("logOutButton").mapToItem(power(), 0, 0).y, 52);
            compare(panel.implicitHeight, power().y + 104);
            tap(button);
            compare(rest.count, 1);
            button.forceActiveFocus();
            keyClick(Qt.Key_Return);
            compare(rest.count, 2);
            keyClick(Qt.Key_Tab);
            verify(tile("logOutButton").activeFocus);
        }

        function test_lock() {
            verify(!tile("lockButton").visible);
            panel.canLock = true;
            const button = tile("lockButton");
            compare(power().height, 104);
            compare(button.width, power().width);
            // Beside Rest.
            panel.canRest = true;
            compare(power().height, 104);
            compare(button.width, power().width / 2);
            tryVerify(() => tile("restButton").mapToItem(power(), 0, 0).x === power().width / 2);
            tap(button);
            compare(lock.count, 1);
            compare(rest.count, 0);
            button.forceActiveFocus();
            keyClick(Qt.Key_Return);
            compare(lock.count, 2);
            keyClick(Qt.Key_Tab);
            verify(tile("restButton").activeFocus);
            keyClick(Qt.Key_Tab);
            verify(tile("logOutButton").activeFocus);
        }

        function power() {
            return tile("logOutButton").parent.parent;
        }

        // The rows of the list that is open.
        function row(name) {
            const found = findChild(tile("soundList"), name);
            verify(found, name);
            return found;
        }

        // Backwards from Log Out, past the buttons that are not there.
        function test_backwards_data() {
            return [
                { tag: "neither", rest: false, lock: false, order: ["inputTile"] },
                { tag: "rest", rest: true, lock: false, order: ["restButton", "inputTile"] },
                { tag: "lock", rest: false, lock: true, order: ["lockButton", "inputTile"] },
                { tag: "both", rest: true, lock: true, order: ["restButton", "lockButton", "inputTile"] },
            ];
        }
        function test_backwards(data) {
            panel.canRest = data.rest;
            panel.canLock = data.lock;
            tile("logOutButton").forceActiveFocus();
            for (const name of data.order) {
                keyClick(Qt.Key_Backtab, Qt.ShiftModifier);
                verify(tile(name).activeFocus, name);
            }
        }
        function test_7_what_plays_and_what_records() {
            compare(tile("outputTile").name, "ARZOPA");
            compare(tile("inputTile").name, "AB13X Headset Adapter");
            panel.inputName = "";
            compare(tile("inputTile").name, "None");
            panel.soundAvailable = false;
            compare(tile("outputTile").name, "Unavailable");
        }

        // A tap opens the outputs under the tiles, and the power buttons make
        // room; a tap on one asks for it, and the tick follows the source.
        function test_7_choose_an_output() {
            tap(tile("outputTile"));
            compare(panel.soundOpen, "output");
            const list = tile("soundList");
            tryCompare(panel, "settled", true);
            verify(list.visible);
            compare([list.x, list.y, list.width], [0, 252, 324]);
            verify(list.height > 88, list.height);
            compare(power().y, 252 + list.height + 12);
            verify(row("output-ARZOPA").checked);
            verify(!row("output-JBL Flip 5").checked);
            compare(row("output-JBL Flip 5").subtitle, "Bluetooth");
            tap(row("output-JBL Flip 5"));
            compare(output.count, 1);
            compare(output.signalArguments[0][0], "jbl");
            // Not before the source says so; and the list stays.
            verify(!row("output-JBL Flip 5").checked);
            outputs.setProperty(0, "current", false);
            outputs.setProperty(1, "current", true);
            verify(row("output-JBL Flip 5").checked);
            compare(panel.soundOpen, "output");
            // The one in use is not asked for again.
            tap(row("output-JBL Flip 5"));
            compare(output.count, 1);
            // A device that comes is in the list at once, and there is room.
            const before = list.height;
            outputs.append({ device: "jack", name: "Headphones", detail: "Built-in", current: false });
            tryVerify(() => panel.settled && list.height > before);
            tap(tile("outputTile"));
            compare(panel.soundOpen, "");
            tryCompare(panel, "settled", true);
            verify(!list.visible);
            compare(power().y, 252);
        }

        function test_7_choose_a_microphone() {
            tap(tile("outputTile"));
            tryCompare(panel, "settled", true);
            // From one list to the other.
            tap(tile("inputTile"));
            compare(panel.soundOpen, "input");
            tryCompare(panel, "settled", true);
            inputs.append({ device: "desk", name: "Desk Mic", detail: "USB", current: false });
            tryCompare(panel, "settled", true);
            verify(row("input-AB13X Headset Adapter").checked);
            tap(row("input-Desk Mic"));
            compare(input.count, 1);
            compare(input.signalArguments[0][0], "desk");
            compare(output.count, 0);
        }

        function test_7_nothing_to_choose() {
            inputs.clear();
            tap(tile("inputTile"));
            tryCompare(panel, "settled", true);
            verify(findChild(row("inputList"), "none").visible);
            compare(findChild(row("inputList"), "none").text, "No Microphone");
        }

        function test_7_choose_with_the_keyboard() {
            tile("outputTile").forceActiveFocus();
            keyClick(Qt.Key_Space);
            compare(panel.soundOpen, "output");
            keyClick(Qt.Key_Tab);
            verify(tile("inputTile").activeFocus);
            keyClick(Qt.Key_Tab);
            verify(row("output-ARZOPA").activeFocus);
            keyClick(Qt.Key_Tab);
            verify(row("output-JBL Flip 5").activeFocus);
            keyClick(Qt.Key_Return);
            compare(output.count, 1);
            // The device goes with the keyboard on it: the keys still reach
            // the panel.
            outputs.remove(1);
            tryVerify(() => tile("soundList").activeFocus || tile("outputTile").activeFocus);
            // Escape closes the list first, and the keyboard is on its tile.
            verify(panel.closeList());
            compare(panel.soundOpen, "");
            verify(tile("outputTile").activeFocus);
            verify(!panel.closeList());
            tryCompare(panel, "settled", true);
            keyClick(Qt.Key_Tab);
            keyClick(Qt.Key_Tab);
            verify(tile("logOutButton").activeFocus);
        }

        // A small screen: the list scrolls, and shows what the keyboard is on.
        function test_7_many_on_a_small_screen() {
            for (let i = 0; i < 6; ++i)
                outputs.append({ device: "more" + i, name: "More " + i, detail: "USB", current: false });
            panel.maxHeight = 432;
            tap(tile("outputTile"));
            tryCompare(panel, "settled", true);
            const list = tile("soundList");
            verify(panel.implicitHeight <= 432, panel.implicitHeight);
            const last = row("output-More 5");
            verify(last.mapToItem(list, 0, 0).y > list.height);
            last.forceActiveFocus();
            tryVerify(() => last.mapToItem(list, 0, last.height).y <= list.height);
        }

        // The one in use is in view when the list opens, also when it is far
        // down.
        function test_7_opens_at_the_one_in_use() {
            for (let i = 0; i < 6; ++i)
                outputs.append({ device: "more" + i, name: "More " + i, detail: "USB", current: false });
            outputs.setProperty(0, "current", false);
            outputs.setProperty(5, "current", true);
            panel.maxHeight = 432;
            const list = tile("soundList");
            const seen = r => r.mapToItem(list, 0, 0).y >= 0 && r.mapToItem(list, 0, r.height).y <= list.height;
            tap(tile("outputTile"));
            tryCompare(panel, "settled", true);
            verify(seen(row("output-More 3")));
            verify(!seen(row("output-ARZOPA")));
            // The microphones are few: from the top.
            tap(tile("inputTile"));
            tryCompare(panel, "settled", true);
            verify(seen(row("input-AB13X Headset Adapter")));
        }

        // Opened again, it is as it was at first.
        function test_8_one_screen_has_no_screens_tile() {
            verify(!tile("screensTile").visible);
            compare(tile("outputTile").y, 2 * (panel.unit + panel.gap));
            panel.arrangements = screens("extend");
            verify(tile("screensTile").visible);
            compare(tile("screensTile").y, 2 * (panel.unit + panel.gap));
            compare(tile("outputTile").y, tile("screensTile").y + tile("screensTile").height + panel.gap);
            compare(tile("screensTile").width, panel.implicitWidth);
        }

        function test_8_choose_how_the_screens_work() {
            panel.arrangements = screens("extend");
            const choice = value => tile("arrangement-" + value);
            tryVerify(() => choice("only:HDMI-A-2") !== null && choice("only:HDMI-A-2").x > 0);
            verify(choice("extend").checked && !choice("duplicate").checked);
            compare(choice("only:HDMI-A-1").text, "ARZOPA Only");
            // The first and the second one, by their numbers.
            const numbers = value => {
                const all = [];
                const look = item => {
                    if (item.objectName === "number" && item.visible)
                        all.push(item.text);
                    Array.from(item.children).forEach(look);
                };
                look(choice(value));
                return all.join();
            };
            compare(["extend", "duplicate", "only:HDMI-A-1", "only:HDMI-A-2"].map(numbers), ["", "", "1", "2"]);
            mouseClick(choice("duplicate"));
            compare(arrangement.count, 1);
            compare(arrangement.signalArguments[0][0], "duplicate");
            // The mark follows the source, and the tiles are the same ones.
            const before = choice("duplicate");
            verify(!before.checked);
            panel.arrangements = screens("duplicate");
            compare(choice("duplicate"), before);
            verify(before.checked && !choice("extend").checked);
            // The one in use is not asked for again.
            mouseClick(choice("duplicate"));
            compare(arrangement.count, 1);
            // Nothing in common: greyed out, and it takes no tap.
            panel.arrangements = screens("extend", false);
            verify(choice("duplicate").opacity < 1);
            mouseClick(choice("duplicate"));
            compare(arrangement.count, 1);
        }

        function test_8_screens_with_the_keyboard() {
            panel.arrangements = screens("duplicate", true);
            tryVerify(() => tile("arrangement-only:HDMI-A-2") !== null);
            tile("volumeSlider").forceActiveFocus();
            keyClick(Qt.Key_Tab);
            verify(tile("screensTile").activeFocus);
            // From the one in use.
            compare(tile("screensTile").at, 1);
            keyClick(Qt.Key_Right);
            keyClick(Qt.Key_Right);
            keyClick(Qt.Key_Right);
            compare(tile("screensTile").at, 3);
            keyClick(Qt.Key_Return);
            compare(arrangement.signalArguments[0][0], "only:HDMI-A-2");
            keyClick(Qt.Key_Tab);
            verify(tile("outputTile").activeFocus);
            // Past the one that is not possible.
            panel.arrangements = screens("extend", false);
            panel.focusScreens();
            verify(tile("screensTile").activeFocus);
            compare(tile("screensTile").at, 0);
            keyClick(Qt.Key_Right);
            compare(tile("screensTile").at, 2);
            keyClick(Qt.Key_Space);
            compare(arrangement.signalArguments[1][0], "only:HDMI-A-1");
            keyClick(Qt.Key_Left);
            compare(tile("screensTile").at, 0);
        }

        function test_7_closed_again() {
            tap(tile("outputTile"));
            tryCompare(panel, "settled", true);
            panel.reset();
            verify(!tile("soundList").visible);
            compare(power().y, 252);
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
