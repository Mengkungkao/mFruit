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
        textSize: Sizes.statusText(height)
        glyphSize: Sizes.statusGlyph(height)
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
            // The last item stops at the right margin.
            const last = item("keyboardButton");
            compare(last.mapToItem(bar, last.width, 0).x, bar.width - 8);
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
            verify(label.truncated);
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
