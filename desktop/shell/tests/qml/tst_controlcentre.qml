// Control Centre's card with the mouse and the keyboard: where things are on
// a large screen, a small upright one and a small lying one, and that nothing
// runs off any of them; what the buttons say; a tap or Space asks for the
// other value and the button shows it until the source follows (or goes back
// if it does not); Tab goes through them in order; Power, Screens and Sound
// turn the card to their own page, and back; the levels move with a press, a
// drag and the arrow keys, and the speaker or Space mutes.
import QtQuick
import QtTest
import MFruit
import "../.."

Item {
    width: 800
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

        x: 12
        y: 12
        width: implicitWidth
        height: implicitHeight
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
            id: restart

            target: panel
            signalName: "restartRequested"
        }
        SignalSpy {
            id: shutDown

            target: panel
            signalName: "shutDownRequested"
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
                value: value, text: text, detail: "These screens have no size in common.", current: value === current,
                possible: value !== "duplicate" || (possible ?? true) }));
        }

        function init() {
            panel.reset();
            panel.maxWidth = 1896;
            panel.maxHeight = 700;
            outputs.clear();
            outputs.append({ device: "hdmi", name: "ARZOPA", detail: "HDMI", current: true });
            outputs.append({ device: "jbl", name: "JBL Flip 5", detail: "Bluetooth", current: false });
            inputs.clear();
            inputs.append({ device: "usb", name: "AB13X Headset Adapter", detail: "USB", current: true });
            panel.arrangements = [];
            panel.canRest = true;
            panel.canLock = true;
            panel.canLogOut = true;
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
            for (const spy of [wifi, bluetooth, dark, dnd, volume, mute, brightness, logOut, restart, shutDown, lock, rest, output, input, arrangement])
                spy.clear();
            tryCompare(panel, "settled", true);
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

        // A page of the card, once it is all there.
        function open(name) {
            tap(tile(name));
            tryCompare(panel, "settled", true);
        }

        // Where it is in the card: left, top, right and bottom.
        function edges(name) {
            const item = tile(name);
            const from = item.mapToItem(panel, 0, 0);
            return [from.x, from.y, from.x + item.width, from.y + item.height].map(Math.round);
        }

        readonly property var everything: ["wifiTile", "bluetoothTile", "doNotDisturbTile", "darkModeTile",
                                           "screensButton", "brightnessSlider", "volumeSlider", "lockButton",
                                           "restButton", "powerButton"]

        // On a large screen a small card, whatever room there is.
        function test_0_card() {
            compare(panel.form, "card");
            compare([panel.width, panel.height], [348, 4 * 66 + 3 * 10 + 24]);
            compare(edges("network"), [12, 12, 169, 154]);
            compare(edges("doNotDisturbTile"), [179, 12, 336, 78]);
            // One screen: no button for them, and Dark Mode has its place.
            verify(!tile("screensButton").visible);
            compare(edges("darkModeTile"), [179, 88, 336, 154]);
            verify(!tile("brightnessSlider").visible);
            compare(edges("volumeSlider"), [12, 164, 336, 230]);
            compare([edges("lockButton")[0], edges("powerButton")[2], edges("powerButton")[3]], [12, 336, 306]);
            compare(tile("doNotDisturbTile").glyph, "bell");
            panel.doNotDisturb = true;
            compare(tile("doNotDisturbTile").glyph, "bellSlash");
            panel.arrangements = screens("extend");
            verify(tile("screensButton").visible);
            compare(edges("darkModeTile")[1], edges("screensButton")[1]);
            verify(edges("darkModeTile")[2] < edges("screensButton")[0]);
            // A backlight: brightness over the volume, and one row more.
            panel.brightnessAvailable = true;
            tryCompare(panel, "settled", true);
            compare(edges("brightnessSlider"), [12, 164, 336, 230]);
            compare(edges("volumeSlider"), [12, 240, 336, 306]);
            compare(panel.height, 5 * 66 + 4 * 10 + 24);
        }

        // On the small screens a finger wants more room: the card is as wide
        // as the screen. Nothing runs off it or covers another.
        function test_0_small_screens_data() {
            return [
                { tag: "HAT upright", width: 456, height: 592, form: "tall", row: 96 },
                { tag: "HAT lying", width: 616, height: 432, form: "wide", row: 116 },
                { tag: "HAT upright, at 125%", width: 360, height: 464, form: "tall", row: 78 },
                { tag: "HAT lying, at 125%", width: 488, height: 336, form: "wide", row: 96 },
                { tag: "800 by 480", width: 776, height: 432, form: "card", row: 66 },
                { tag: "800 by 480, at 125%", width: 616, height: 336, form: "wide", row: 96 },
            ];
        }
        function test_0_small_screens(data) {
            panel.maxWidth = data.width;
            panel.maxHeight = data.height;
            panel.brightnessAvailable = true;
            for (const several of [true, false]) {
                panel.arrangements = several ? screens("extend") : [];
                tryCompare(panel, "settled", true);
                compare(panel.form, data.form);
                compare(panel.row, data.row);
                verify(panel.height <= data.height, panel.height);
                compare(panel.width, data.form === "card" ? 348 : data.width);
                const seen = everything.filter(name => tile(name).visible);
                compare(seen.length, several ? 10 : 9);
                for (const name of seen) {
                    const [left, top, right, bottom] = edges(name);
                    verify(left >= 12 && top >= 12 && right <= panel.width - 12 + 1 && bottom <= panel.height - 12 + 1,
                           name + " " + [left, top, right, bottom]);
                    // A finger's width.
                    verify(right - left >= 64 && bottom - top >= 44, name + " " + [left, top, right, bottom]);
                    for (const other of seen) {
                        const [l, t, r, b] = edges(other);
                        verify(name === other || right <= l || r <= left || bottom <= t || b <= top, name + " over " + other);
                    }
                }
            }
            // So do the pages, with all there is to choose inside the card.
            panel.arrangements = screens("extend");
            for (const [button, names] of [["powerButton", ["logOutButton", "restartButton", "shutDownButton"]],
                                           ["screensButton", ["arrangement-extend", "arrangement-only:HDMI-A-2"]],
                                           ["soundButton", ["soundScroller"]]]) {
                open(button);
                verify(panel.height <= data.height, button + " " + panel.height);
                for (const name of names) {
                    const [left, top, right, bottom] = edges(name);
                    verify(left >= 12 && top >= 56 && right <= panel.width - 11 && bottom <= panel.height - 11,
                           name + " " + [left, top, right, bottom]);
                    verify(bottom - top >= 44, name);
                }
                verify(panel.back());
                tryCompare(panel, "settled", true);
            }
        }

        // Without a backlight a card that lies has no hole.
        function test_0_lying_without_brightness() {
            panel.maxWidth = 616;
            panel.maxHeight = 432;
            tryCompare(panel, "settled", true);
            compare(edges("volumeSlider")[1], edges("doNotDisturbTile")[3] + 12);
            compare(edges("volumeSlider")[3], edges("powerButton")[3]);
        }

        function track(slider) {
            return findChild(slider, "track");
        }

        function test_volume_mute_and_drag() {
            const slider = tile("volumeSlider");
            compare(slider.value, 0.4);
            const speaker = findChild(slider, "glyphArea");
            tap(speaker);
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
            tap(speaker);
            compare(mute.count, 2);
            compare(mute.signalArguments[1][0], false);
            // A move while muted turns the sound on at the new level.
            const groove = track(slider);
            mouseDrag(groove, 30, 13, 60, 0);
            compare(mute.count, 3);
            compare(mute.signalArguments[2][0], false);
            verify(volume.count > 0);
            verify(volume.signalArguments[volume.count - 1][0] > 0.2);
            // Space mutes too.
            slider.forceActiveFocus();
            keyClick(Qt.Key_Space);
            compare(mute.count, 4);
        }

        function test_a_press_on_the_track_goes_there() {
            const groove = track(tile("volumeSlider"));
            const last = () => volume.signalArguments[volume.count - 1][0];
            mouseClick(groove, groove.width - 2, 13);
            compare(last(), 1);
            mouseClick(groove, groove.width / 2, 13);
            fuzzyCompare(last(), 0.5, 0.01);
            mouseClick(groove, 2, 13);
            compare(last(), 0);
        }

        function test_no_output_takes_no_level() {
            panel.volumeAvailable = false;
            const groove = track(tile("volumeSlider"));
            mouseClick(groove, groove.width - 2, 13);
            tap(findChild(tile("volumeSlider"), "glyphArea"));
            compare([volume.count, mute.count], [0, 0]);
            // The microphone can still be chosen.
            open("soundButton");
            compare(panel.page, "sound");
        }

        function test_brightness_moves() {
            panel.brightnessAvailable = true;
            const slider = tile("brightnessSlider");
            compare(slider.value, 0.5);
            const groove = track(slider);
            mouseDrag(groove, groove.width / 2, 13, 60, 0);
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
            compare(tile("bluetoothTile").subtitle, "2 devices");
            panel.bluetoothConnected = 1;
            compare(tile("bluetoothTile").subtitle, "1 device");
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
            panel.arrangements = screens("extend");
            panel.brightnessAvailable = true;
            tryCompare(panel, "settled", true);
            panel.focusFirst();
            const order = ["wifiTile", "bluetoothTile", "doNotDisturbTile", "darkModeTile", "screensButton",
                           "brightnessSlider", "volumeSlider", "soundButton", "lockButton", "restButton", "powerButton"];
            for (const name of order) {
                verify(tile(name).activeFocus, name);
                keyClick(Qt.Key_Tab);
            }
            verify(tile("wifiTile").activeFocus);
            for (const name of order.slice().reverse()) {
                keyClick(Qt.Key_Backtab, Qt.ShiftModifier);
                verify(tile(name).activeFocus, name);
            }
            // Past what is not there.
            panel.arrangements = [];
            panel.brightnessAvailable = false;
            panel.canLock = panel.canRest = false;
            tile("darkModeTile").forceActiveFocus();
            for (const name of ["volumeSlider", "soundButton", "powerButton", "wifiTile"]) {
                keyClick(Qt.Key_Tab);
                verify(tile(name).activeFocus, name);
            }
        }

        function test_4_keys_do_what_taps_do() {
            tile("wifiTile").forceActiveFocus();
            keyClick(Qt.Key_Space);
            compare(wifi.count, 1);
            tile("bluetoothTile").forceActiveFocus();
            keyClick(Qt.Key_Return);
            compare(bluetooth.signalArguments[0][0], false);
            tile("doNotDisturbTile").forceActiveFocus();
            keyClick(Qt.Key_Space);
            compare(dnd.signalArguments[0][0], true);
            tile("volumeSlider").forceActiveFocus();
            keyClick(Qt.Key_Right);
            compare(volume.signalArguments[0][0].toFixed(2), "0.50");
            panel.brightnessAvailable = true;
            tile("brightnessSlider").forceActiveFocus();
            keyClick(Qt.Key_Down);
            compare(brightness.signalArguments[0][0].toFixed(2), "0.40");
        }

        function test_lock_and_rest() {
            tap(tile("lockButton"));
            compare([lock.count, rest.count], [1, 0]);
            tap(tile("restButton"));
            compare([lock.count, rest.count], [1, 1]);
            // Only one of them: the two that are left share the row.
            panel.canLock = false;
            tryVerify(() => edges("restButton")[0] === 12);
            compare(edges("powerButton")[0], edges("restButton")[2] + 10);
            panel.canRest = false;
            compare(edges("powerButton")[0], 12);
        }

        // One button, and the three behind it. None of them acts by itself.
        function test_5_power() {
            verify(tile("logOutButton") === null);
            open("powerButton");
            compare(panel.page, "power");
            verify(tile("logOutButton").activeFocus);
            // What is under the page takes no taps.
            verify(!tile("main").visible);
            compare([logOut.count, restart.count, shutDown.count], [0, 0, 0]);
            tap(tile("logOutButton"));
            tap(tile("restartButton"));
            tap(tile("shutDownButton"));
            compare([logOut.count, restart.count, shutDown.count], [1, 1, 1]);
            compare([wifi.count, volume.count, lock.count, rest.count], [0, 0, 0, 0]);
            // Back with the button, and the keyboard where it was.
            tap(tile("backButton"));
            compare(panel.page, "");
            verify(tile("powerButton").activeFocus);
            tryCompare(panel, "settled", true);
            tryVerify(() => tile("logOutButton") === null);
        }

        // Power's three buttons are round and in the middle, large enough for
        // a finger and not larger, and the card gets as small as they need.
        function test_5_power_is_small_data() {
            return [
                { tag: "monitor", width: 1896, height: 1000 },
                { tag: "HAT upright", width: 456, height: 592 },
                { tag: "HAT lying", width: 616, height: 432 },
                { tag: "HAT lying, at 125%", width: 488, height: 336 },
            ];
        }

        function test_5_power_is_small(data) {
            panel.maxWidth = data.width;
            panel.maxHeight = data.height;
            tryCompare(panel, "settled", true);
            const before = panel.height;
            open("powerButton");
            verify(panel.height < before * 0.66, panel.height + " of " + before);
            const all = ["logOutButton", "restartButton", "shutDownButton"].map(edges);
            for (const [left, top, right, bottom] of all) {
                verify(right - left >= 88 && right - left <= 104, right - left);
                verify(bottom - top >= 72 && bottom - top <= 90, bottom - top);
                compare([top, bottom], [all[0][1], all[0][3]]);
                verify(bottom <= panel.height - 11);
            }
            verify(all[0][2] <= all[1][0] && all[1][2] <= all[2][0]);
            fuzzyCompare(all[0][0], panel.width - all[2][2], 1);
            // And the card as it was.
            verify(panel.back());
            tryCompare(panel, "settled", true);
            compare(panel.height, before);
        }

        // A page can be seen, not only tapped: its title and its choices are
        // drawn, and the card's buttons are not.
        function test_5_pages_are_drawn() {
            panel.arrangements = screens("extend");
            const different = (one, other, name) => {
                const [left, top, right, bottom] = edges(name);
                let count = 0;
                for (let x = left + 2; x < right - 2; x += 2)
                    for (let y = top + 2; y < bottom - 2; y += 2)
                        // The card may be smaller in one of them.
                        count += y < Math.min(one.height, other.height)
                                 && Qt.colorEqual(one.pixel(x, y), other.pixel(x, y)) ? 0 : 1;
                return count;
            };
            for (const [button, name] of [["powerButton", "shutDownButton"], ["screensButton", "arrangement-extend"],
                                          ["soundButton", "output-ARZOPA"]]) {
                open(button);
                const shown = grabImage(panel);
                const chosen = tile(name);
                // Not hidden: the others in its row would move.
                chosen.opacity = 0;
                verify(different(shown, grabImage(panel), "backButton") === 0);
                const was = edges(name);
                verify(was[2] > was[0], name);
                verify(different(shown, grabImage(panel), name) > 50, name + " is not drawn");
                chosen.opacity = 1;
                verify(panel.back());
                tryCompare(panel, "settled", true);
                verify(different(shown, grabImage(panel), "powerButton") > 50);
            }
        }

        function test_5_power_with_the_keyboard() {
            tile("powerButton").forceActiveFocus();
            keyClick(Qt.Key_Return);
            tryCompare(panel, "settled", true);
            keyClick(Qt.Key_Tab);
            verify(tile("restartButton").activeFocus);
            keyClick(Qt.Key_Tab);
            keyClick(Qt.Key_Return);
            compare(shutDown.count, 1);
            // Around the page, and never to what is under it.
            keyClick(Qt.Key_Tab);
            verify(tile("backButton").activeFocus);
            keyClick(Qt.Key_Space);
            compare(panel.page, "");
        }

        function test_5_what_is_not_allowed() {
            panel.canLogOut = false;
            open("powerButton");
            tap(tile("logOutButton"));
            compare(logOut.count, 0);
            verify(tile("restartButton").activeFocus);
        }

        function test_5_opens_as_it_was_at_first() {
            open("powerButton");
            panel.reset();
            compare(panel.page, "");
            verify(panel.settled);
            verify(tile("main").visible);
            verify(!panel.back());
        }

        // A list's row.
        function row(name) {
            const found = tile(name);
            verify(found, name);
            return found;
        }

        // A tap on one asks for it, and the tick follows the source.
        function test_7_choose_an_output() {
            open("soundButton");
            verify(row("output-ARZOPA").checked);
            verify(row("output-ARZOPA").activeFocus);
            compare(row("output-JBL Flip 5").subtitle, "Bluetooth");
            tap(row("output-JBL Flip 5"));
            compare(output.count, 1);
            compare(output.signalArguments[0][0], "jbl");
            // Not before the source says so; and the page stays.
            verify(!row("output-JBL Flip 5").checked);
            outputs.setProperty(0, "current", false);
            outputs.setProperty(1, "current", true);
            verify(row("output-JBL Flip 5").checked);
            compare(panel.page, "sound");
            // The one in use is not asked for again.
            tap(row("output-JBL Flip 5"));
            compare(output.count, 1);
            // A device that comes is in the list at once.
            outputs.append({ device: "jack", name: "Headphones", detail: "Built-in", current: false });
            tryVerify(() => tile("output-Headphones") !== null);
        }

        function test_7_choose_a_microphone() {
            inputs.append({ device: "desk", name: "Desk Mic", detail: "USB", current: false });
            open("soundButton");
            verify(row("input-AB13X Headset Adapter").checked);
            row("input-Desk Mic").forceActiveFocus();
            keyClick(Qt.Key_Return);
            compare(input.signalArguments[0][0], "desk");
            compare(output.count, 0);
        }

        function test_7_nothing_to_choose() {
            inputs.clear();
            outputs.clear();
            open("soundButton");
            compare(findChild(tile("outputList"), "none").text, "No Speakers or Headphones");
            verify(findChild(tile("inputList"), "none").visible);
            keyClick(Qt.Key_Tab);
            verify(tile("backButton").activeFocus);
        }

        // The device goes with the keyboard on it: the keys still reach the
        // card.
        function test_7_a_device_that_goes() {
            open("soundButton");
            row("output-JBL Flip 5").forceActiveFocus();
            outputs.remove(1);
            tryVerify(() => tile("output-JBL Flip 5") === null);
            keyClick(Qt.Key_Tab);
            let item = panel.Window.activeFocusItem;
            while (item !== null && item !== panel)
                item = item.parent;
            compare(item, panel);
        }

        // More than there is room for: the page scrolls, opens at the one in
        // use and shows what the keyboard is on.
        function test_7_many_on_a_small_screen() {
            for (let i = 0; i < 8; ++i)
                outputs.append({ device: "more" + i, name: "More " + i, detail: "USB", current: false });
            outputs.setProperty(0, "current", false);
            outputs.setProperty(8, "current", true);
            panel.maxWidth = 616;
            panel.maxHeight = 432;
            const page = () => tile("soundScroller");
            const seen = r => r.mapToItem(page(), 0, 0).y >= -1
                              && r.mapToItem(page(), 0, r.height).y <= page().height + 1;
            open("soundButton");
            verify(panel.height <= 432);
            tryVerify(() => seen(row("output-More 6")));
            verify(!seen(row("output-ARZOPA")));
            row("output-ARZOPA").forceActiveFocus();
            tryVerify(() => seen(row("output-ARZOPA")));
        }

        // The other screen is pulled out with the page open.
        function test_8_the_other_screen_goes() {
            panel.arrangements = screens("extend");
            open("screensButton");
            panel.arrangements = [];
            compare(panel.page, "");
            verify(tile("wifiTile").activeFocus);
            panel.focusScreens();
            verify(tile("wifiTile").activeFocus);
        }

        function test_8_choose_how_the_screens_work() {
            panel.arrangements = screens("extend");
            open("screensButton");
            const choice = value => tile("arrangement-" + value);
            tryVerify(() => choice("only:HDMI-A-2") !== null && choice("only:HDMI-A-2").y > 0);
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
            verify(findChild(choice("duplicate"), "why").visible);
            mouseClick(choice("duplicate"));
            compare(arrangement.count, 1);
        }

        // Super+P: the page at once, with the keyboard at the one in use.
        function test_8_screens_with_the_keyboard() {
            panel.arrangements = screens("duplicate", true);
            panel.focusScreens();
            compare(panel.page, "screens");
            tryCompare(panel, "settled", true);
            verify(tile("screensChoices").activeFocus);
            compare(tile("screensChoices").at, 1);
            for (let i = 0; i < 3; ++i)
                keyClick(Qt.Key_Right);
            compare(tile("screensChoices").at, 3);
            keyClick(Qt.Key_Return);
            compare(arrangement.signalArguments[0][0], "only:HDMI-A-2");
            keyClick(Qt.Key_Up);
            compare(tile("screensChoices").at, 1);
            keyClick(Qt.Key_Down);
            compare(tile("screensChoices").at, 3);
            // Past the one that is not possible.
            panel.arrangements = screens("extend", false);
            keyClick(Qt.Key_Up);
            compare(tile("screensChoices").at, 3);
            keyClick(Qt.Key_Left);
            keyClick(Qt.Key_Left);
            compare(tile("screensChoices").at, 0);
            keyClick(Qt.Key_Right);
            compare(tile("screensChoices").at, 2);
            keyClick(Qt.Key_Space);
            compare(arrangement.signalArguments[1][0], "only:HDMI-A-1");
        }

        function test_6_what_is_not_there_takes_no_taps() {
            panel.bluetoothAvailable = false;
            compare(tile("bluetoothTile").subtitle, "Unavailable");
            tap(tile("bluetoothTile"));
            compare(bluetooth.count, 0);
        }
    }
}
