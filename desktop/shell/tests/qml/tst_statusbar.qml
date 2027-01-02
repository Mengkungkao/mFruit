// The status bar with the mouse: its height on each screen, the items in a
// Mac's order (the app in front on the left; Do Not Disturb, Search,
// Wi-Fi, Bluetooth, Sound, low voltage, Battery, Control Centre, the date
// and time and, in the corner, Keyboard on the right), which show when, what a click asks
// for, and the pointer moving from one menu's icon to another while a menu
// is open.
import QtQuick
import QtTest
import MFruit
import "../.."
import "../../sizes.js" as Sizes

Item {
    width: 1280
    height: 120

    StatusBarContent {
        id: bar

        width: 1280
        height: Sizes.statusBar(1280, 720)
        // As StatusBar.qml has them: from the bar's height for a mouse.
        textSize: Sizes.statusText(touchTargets ? 32 : height)
        glyphSize: Sizes.statusGlyph(touchTargets ? 32 : height)
        appName: "Thonny"
        now: new Date(2026, 11, 24, 23, 58)
        doNotDisturb: true
        wifiAvailable: true
        wifiEnabled: true
        networkKind: "wifi"
        wifiStrength: 72
        bluetoothAvailable: true
        bluetoothPowered: true
        bluetoothConnected: 1
        volumeAvailable: true
        volume: 0.4
        underVoltage: true
        hasBattery: true
        batteryPercentage: 50
        keyboardAvailable: true
    }

    TestCase {
        name: "StatusBar"
        when: windowShown

        SignalSpy {
            id: menu

            target: bar
            signalName: "menuRequested"
        }
        SignalSpy {
            id: search

            target: bar
            signalName: "searchRequested"
        }
        SignalSpy {
            id: keyboard

            target: bar
            signalName: "keyboardRequested"
        }
        SignalSpy {
            id: controlCentre

            target: bar
            signalName: "controlCentreRequested"
        }
        SignalSpy {
            id: notifications

            target: bar
            signalName: "notificationsRequested"
        }
        SignalSpy {
            id: laidOut

            target: bar
            signalName: "laidOut"
        }

        SignalSpy {
            id: closeAsked

            target: bar
            signalName: "closeRequested"
        }
        SignalSpy {
            id: minimizeAsked

            target: bar
            signalName: "minimizeRequested"
        }
        SignalSpy {
            id: restoreAsked

            target: bar
            signalName: "restoreRequested"
        }

        readonly property var windowButtons: ["windowCloseButton", "windowMinimizeButton", "windowRestoreButton"]
        readonly property var order: ["doNotDisturbIndicator", "searchButton", "wifiButton",
            "bluetoothButton", "soundButton", "underVoltageIndicator", "batteryButton", "controlCentreButton",
            "clockButton", "keyboardButton"]

        function item(name) {
            const found = findChild(bar, name);
            verify(found, name);
            return found;
        }
        function centre(name) {
            const it = item(name);
            return it.mapToItem(bar, it.width / 2, it.height / 2);
        }

        function init() {
            bar.width = 1280;
            bar.height = Sizes.statusBar(1280, 720);
            bar.appName = "Thonny";
            bar.openItem = "";
            bar.keyboardVisible = false;
            bar.windowButtons = false;
            bar.touchTargets = false;
            closeAsked.clear();
            minimizeAsked.clear();
            restoreAsked.clear();
            bar.keyboardAvailable = true;
            bar.hasBattery = true;
            bar.doNotDisturb = true;
            bar.bluetoothPowered = true;
            bar.networkKind = "wifi";
            menu.clear();
            search.clear();
            keyboard.clear();
            controlCentre.clear();
            notifications.clear();
            mouseMove(bar, 640, bar.height + 40);
            wait(0);
        }

        function test_sizes() {
            compare(Sizes.statusBar(1920, 1080), 38);
            compare(Sizes.statusBar(1080, 1920), 38);
            compare(Sizes.statusBar(1280, 720), 32);
            compare(Sizes.statusBar(800, 480), 32);
            compare(Sizes.statusBar(3840, 2160), 44);
            // A screen for fingers: as tall as a finger needs, however small.
            compare(Sizes.statusBar(640, 480, true), 44);
            compare(Sizes.statusBar(480, 640, true), 44);
            compare(Sizes.statusBar(3840, 2160, true), 44);
            compare(Sizes.statusBar(640, 480, false), 32);
            compare(Sizes.statusText(32), 13);
            compare(Sizes.statusText(38), 14);
            compare(Sizes.statusText(44), 16);
            compare(Sizes.statusGlyph(32), 16);
            compare(Sizes.statusGlyph(38), 18);
            compare(Sizes.statusGlyph(44), 20);
        }

        function test_order() {
            let x = -1;
            for (const name of order) {
                const it = item(name);
                verify(it.visible, name);
                const left = it.mapToItem(bar, 0, 0).x;
                verify(left > x, name + " at " + left + " after " + x);
                x = left;
            }
            compare(item("appName").mapToItem(bar, 0, 0).x, 16);
            compare(item("appName").text, "Thonny");
            // The keyboard's button goes into the corner itself.
            const last = item("keyboardButton");
            compare(last.mapToItem(bar, last.width, 0).x, bar.width);
            // Without it, the clock stops at the right margin.
            bar.keyboardAvailable = false;
            wait(50);
            const clock = item("clockButton");
            compare(clock.mapToItem(bar, clock.width, 0).x, bar.width - 8);
        }

        // The corner is found without aiming: a press at its very edge, or
        // at the button's far end, counts; and on a screen for fingers there
        // is room for one.
        function test_keyboard_button_fills_the_corner_data() {
            return [
                { tag: "monitor", width: 1920, height: 1080, touch: false, least: 48 },
                { tag: "small monitor", width: 1280, height: 720, touch: false, least: 48 },
                { tag: "Whisplay, on its side", width: 640, height: 480, touch: true, least: 72 },
                { tag: "Whisplay, upright", width: 480, height: 640, touch: true, least: 64 },
            ];
        }
        function test_keyboard_button_fills_the_corner(data) {
            bar.width = data.width;
            bar.height = Sizes.statusBar(data.width, data.height, data.touch);
            bar.touchTargets = data.touch;
            wait(50);
            const button = item("keyboardButton");
            verify(button.width >= data.least, "width " + button.width);
            compare(button.height, bar.height);
            const left = button.mapToItem(bar, 0, 0).x;
            const clock = item("clockButton");
            verify(clock.mapToItem(bar, clock.width, 0).x <= left);
            let presses = 0;
            for (const [x, y] of [[bar.width - 1, 0], [bar.width - 1, bar.height - 1],
                                  [left + 1, 1], [left + 1, bar.height - 2]]) {
                mouseClick(bar, x, y);
                compare(keyboard.count, ++presses, x + "," + y);
            }
            compare(notifications.count, 0);
        }

        function test_visibility() {
            bar.keyboardAvailable = false;
            bar.hasBattery = false;
            bar.doNotDisturb = false;
            bar.bluetoothPowered = false;
            bar.networkKind = "none";
            wait(0);
            verify(!item("keyboardButton").visible);
            verify(!item("batteryButton").visible);
            verify(!item("doNotDisturbIndicator").visible);
            verify(item("bluetoothButton").visible);
            verify(item("bluetoothGlyph").opacity < 1);
            verify(item("wifiGlyph").opacity < 1);
            verify(item("wifiButton").visible);
        }

        function test_clicks() {
            for (const [name, spy] of [["searchButton", search], ["keyboardButton", keyboard],
                                       ["controlCentreButton", controlCentre], ["clockButton", notifications]]) {
                const at = centre(name);
                mouseClick(bar, at.x, at.y);
                compare(spy.count, 1, name);
            }
            compare(menu.count, 0);
            for (const [name, kind] of [["wifiButton", "wifi"], ["bluetoothButton", "bluetooth"],
                                        ["soundButton", "sound"], ["batteryButton", "battery"]]) {
                menu.clear();
                const at = centre(name);
                mouseClick(bar, at.x, at.y);
                compare(menu.count, 1, name);
                compare(menu.signalArguments[0][0], kind);
                const it = item(name);
                const corner = it.mapToItem(bar, 0, 0);
                const anchor = menu.signalArguments[0][1];
                compare(anchor.x, corner.x);
                compare(anchor.y, corner.y);
                compare(anchor.width, it.width);
                compare(anchor.height, it.height);
            }
        }

        function test_hover_switches_only_while_open() {
            let at = centre("soundButton");
            mouseMove(bar, at.x, at.y);
            wait(50);
            compare(menu.count, 0, "nothing opens on hover alone");
            mouseMove(bar, 640, bar.height + 40);
            bar.openItem = "wifi";
            at = centre("soundButton");
            mouseMove(bar, at.x, at.y);
            tryCompare(menu, "count", 1);
            compare(menu.signalArguments[0][0], "sound");
            // An item with no menu: nothing.
            at = centre("searchButton");
            mouseMove(bar, at.x, at.y);
            wait(50);
            compare(menu.count, 1);
            // Back over the one that is open: nothing new.
            at = centre("wifiButton");
            mouseMove(bar, at.x, at.y);
            wait(50);
            compare(menu.count, 1);
        }

        // A window in full screen has its buttons here, before its name: red,
        // yellow, green, as they were on the window.
        function test_window_buttons() {
            const label = item("appName");
            const alone = label.mapToItem(bar, 0, 0).x;
            for (const name of windowButtons)
                verify(!item(name).visible, name);
            bar.windowButtons = true;
            wait(0);
            let end = 0;
            for (const name of windowButtons) {
                const button = item(name);
                verify(button.visible, name);
                verify(button.width >= 28 && button.height >= 24, name);
                verify(button.Accessible.name !== "", name);
                const x = button.mapToItem(bar, 0, 0).x;
                verify(x >= end, name);
                end = x + button.width;
            }
            verify(label.mapToItem(bar, 0, 0).x >= end);
            verify(label.mapToItem(bar, 0, 0).x > alone);
            bar.windowButtons = false;
            wait(0);
            compare(label.mapToItem(bar, 0, 0).x, alone);
        }

        function test_window_buttons_click() {
            bar.windowButtons = true;
            wait(0);
            const spies = [closeAsked, minimizeAsked, restoreAsked];
            for (let i = 0; i < 3; ++i) {
                const at = centre(windowButtons[i]);
                mouseClick(bar, at.x, at.y);
                for (let j = 0; j < 3; ++j)
                    compare(spies[j].count, j <= i ? 1 : 0, windowButtons[i]);
            }
        }

        // As on a window's title bar; and only where there is a window to
        // restore.
        function test_double_click_on_the_name_restores() {
            const at = centre("appName");
            mouseDoubleClickSequence(bar, 24, at.y);
            compare(restoreAsked.count, 0);
            bar.windowButtons = true;
            wait(0);
            const label = item("appName");
            const x = label.mapToItem(bar, 0, 0).x + 10;
            mouseClick(bar, x, at.y);
            compare(restoreAsked.count, 0);
            wait(600);
            mouseDoubleClickSequence(bar, x, at.y);
            compare(restoreAsked.count, 1);
        }

        // For a finger, on a built-in screen, wider; and on the narrowest
        // (the Whisplay HAT Plus: 480 by 640) the name, the date and the
        // battery's number give way, so that nothing covers the buttons.
        function test_window_buttons_fit_a_small_touch_screen_data() {
            return [
                { tag: "usual", dnd: false, battery: false, voltage: false, least: 44 },
                { tag: "battery", dnd: false, battery: true, voltage: false, least: 28 },
                { tag: "battery and Do Not Disturb", dnd: true, battery: true, voltage: false, least: 28 },
            ];
        }
        function test_window_buttons_fit_a_small_touch_screen(data) {
            bar.width = 480;
            bar.height = Sizes.statusBar(480, 640, true);
            bar.doNotDisturb = data.dnd;
            bar.hasBattery = data.battery;
            bar.underVoltage = data.voltage;
            bar.windowButtons = true;
            bar.touchTargets = true;
            wait(50);
            let end = 0;
            for (const name of windowButtons) {
                verify(item(name).width >= data.least, name + " " + item(name).width);
                end = item(name).mapToItem(bar, item(name).width, 0).x;
            }
            const first = item(data.dnd ? "doNotDisturbIndicator" : "searchButton").mapToItem(bar, 0, 0).x;
            bar.underVoltage = true;
            verify(end <= first, end + " " + first);
            verify(item("appName").width >= 0);
            const time = Qt.formatTime(bar.now, bar.timeFormat);
            compare(bar.clockText, time);
            bar.width = 1280;
            verify(bar.clockText.length > time.length);
        }

        function test_open_highlight() {
            bar.openItem = "bluetooth";
            wait(0);
            verify(item("bluetoothButton").highlighted);
            for (const name of ["searchButton", "keyboardButton", "wifiButton", "soundButton", "batteryButton",
                                "controlCentreButton", "clockButton"])
                verify(!item(name).highlighted, name);
            bar.openItem = "controlCentre";
            wait(0);
            verify(item("controlCentreButton").highlighted);
            bar.openItem = "notifications";
            wait(0);
            verify(item("clockButton").highlighted);
            bar.openItem = "";
            bar.keyboardVisible = true;
            wait(0);
            verify(item("keyboardButton").highlighted);
        }

        function test_long_app_name_elides() {
            // On a small screen, where it cannot fit.
            bar.width = 800;
            bar.height = Sizes.statusBar(800, 480);
            bar.appName = "An app with a very long name that goes on and on for sixty char";
            wait(0);
            const label = item("appName");
            let first = null;
            for (const name of order) {
                if (item(name).visible) {
                    first = item(name);
                    break;
                }
            }
            verify(label.mapToItem(bar, label.width, 0).x <= first.mapToItem(bar, 0, 0).x - 16);
            // The text is laid out again with the next frame.
            tryVerify(() => label.truncated);
        }

        function test_small_screen_fits() {
            bar.width = 800;
            bar.height = Sizes.statusBar(800, 480);
            wait(0);
            const clock = item("clockButton");
            verify(clock.mapToItem(bar, clock.width, 0).x <= 800 - 8);
            verify(item("appName").width >= 0);
            const first = item("doNotDisturbIndicator");
            verify(first.mapToItem(bar, 0, 0).x > 16);
        }

        // The bar says when its icons have moved, so the shell can log where
        // they are (for the session test, which clicks them): when one comes
        // or goes, and when the bar changes width.
        function test_laid_out_when_icons_move() {
            laidOut.clear();
            bar.keyboardAvailable = false;
            tryVerify(() => laidOut.count > 0);
            laidOut.clear();
            bar.width = 1000;
            tryVerify(() => laidOut.count > 0);
            // Back as init() leaves it, laid out, for the next test: the
            // width moves the icons at once, the keyboard's button once the
            // row has placed it.
            bar.width = 1280;
            laidOut.clear();
            bar.keyboardAvailable = true;
            tryVerify(() => laidOut.count > 0);
        }

        function test_unread_dot() {
            bar.unreadNotifications = 0;
            wait(0);
            verify(!item("unreadDot").visible);
            bar.unreadNotifications = 2;
            wait(0);
            verify(item("unreadDot").visible);
            const dot = item("unreadDot");
            const clock = item("clockButton");
            verify(dot.mapToItem(bar, dot.width, 0).x <= clock.mapToItem(bar, clock.width, 0).x);
            bar.unreadNotifications = 0;
        }

        function test_clock_text() {
            const text = item("clockLabel").text;
            verify(text.indexOf(Qt.formatDate(bar.now, "ddd d MMM")) === 0, text);
            const time = Qt.formatTime(bar.now, bar.timeFormat);
            verify(text.endsWith(time), text);
        }

        // 12 or 24 hours, as the person chose in Settings, at once.
        function test_clock_format() {
            const regional = bar.timeFormat;
            bar.timeFormat = "h:mm AP";
            verify(item("clockLabel").text.endsWith("  11:58 PM"), item("clockLabel").text);
            bar.timeFormat = "HH:mm";
            verify(item("clockLabel").text.endsWith("  23:58"), item("clockLabel").text);
            bar.timeFormat = regional;
        }
    }
}
