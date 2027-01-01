// The Date & Time page with the mouse and the keyboard, against a stand-in
// for mfruitos-system on a private bus (mockBus of tst_qml.cpp) and GNOME's
// settings in memory: the time zone, 12 or 24 hours, the clock setting
// itself from the network, and the date and time by hand.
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
        name: "DateTime"
        when: windowShown

        property SettingsView view: null

        function find(name, parent) {
            const found = findChild(parent ?? view, name);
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

        // The page, once mfruitos-system answered and its rows are laid out.
        function startPage(values, deny) {
            mockBus.configureSystem(values, deny ?? false);
            const page = start("datetime");
            tryCompare(page.system, "available", true);
            tryVerify(() => find("item-automatic").mapToItem(view, 0, 0).y
                            > find("item-timezone").mapToItem(view, 0, 0).y + 40);
            return page;
        }

        // A sheet, once it is in place.
        function whenOpen(sheet) {
            tryVerify(() => sheet.opened && sheet.panel.y + sheet.panel.height < view.height + 1);
            return sheet;
        }

        function type(text) {
            for (const letter of text)
                keyClick(letter);
        }

        function set(call) {
            return mockBus.systemCalls(call);
        }

        function init() {
            if (!mockBus)
                skip("needs dbus-daemon and python3-dbusmock");
            Theme.reduceMotion = true;
        }

        function cleanupTestCase() {
            if (mockBus)
                mockBus.resetSystem("GB");
        }

        function test_automatic_shown() {
            const page = startPage({ timezone: "Asia/Kolkata", networkTime: true });
            compare(find("item-timezone").value, "Kolkata, GMT+5:30");
            verify(find("item-automatic").checked);
            verify(!find("item-date").visible);
            verify(!find("item-time").visible);
            const time = find("clockTime");
            compare(time.text, Qt.formatTime(page.clock.now, page.clock.timeFormat));
            verify(find("clockDate").text.includes(String(page.clock.now.getFullYear())), find("clockDate").text);
            // What the network did is said below.
            const group = find("automaticGroup");
            compare(group.footer, page.clockState.synchronised ? "Set from the network."
                                                               : "Waiting for the network to set the clock.");
            verify(page.clockState.active);
            // The keyboard starts on the first setting.
            verify(find("item-timezone").activeFocus);
        }

        function test_timezone() {
            const page = startPage({ timezone: "Europe/London", networkTime: true });
            const row = find("item-timezone");
            verify(row.value.startsWith("London, GMT"), row.value);
            mouseClick(row);
            const sheet = page.zoneSheet;
            tryVerify(() => sheet.opened);
            // The list has the keyboard, and typing goes to the search field.
            const search = find("zoneSearch");
            verify(!search.activeFocus);
            tryVerify(() => find("zoneList").activeFocus);
            // The one in use is ticked and in view.
            const list = find("zoneList");
            tryVerify(() => findChild(sheet, "zone-Europe/London") !== null);
            verify(findChild(sheet, "zone-Europe/London").checked);
            type("kolkata");
            verify(search.activeFocus);
            compare(list.count, 1);
            const place = findChild(sheet, "zone-Asia/Kolkata");
            compare(place.text, "Kolkata");
            compare(place.subtitle, "India, GMT+5:30");
            compare(place.value, page.zones.time("Asia/Kolkata", page.clock.now, page.clock.timeFormat));
            keyClick(Qt.Key_Return);
            verify(!sheet.opened);
            tryCompare(row, "value", "Kolkata, GMT+5:30");
            compare(set("Set").length, 1);
            compare(set("Set")[0][0], "timezone");
            compare(set("Set")[0][1], "Asia/Kolkata");
            verify(row.activeFocus);
        }

        function test_timezone_refused() {
            const page = startPage({ timezone: "Europe/London", networkTime: true }, true);
            const row = find("item-timezone");
            mouseClick(row);
            tryVerify(() => page.zoneSheet.opened);
            type("sydney");
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Return);
            tryVerify(() => page.messageAlert.opened);
            compare(page.messageAlert.title, "Could not change the time zone");
            compare(page.messageAlert.message, "Only an administrator can change this.");
            verify(row.value.startsWith("London, GMT"), row.value);
            keyClick(Qt.Key_Return);
            tryVerify(() => !page.messageAlert.opened);
            verify(row.activeFocus);
        }

        // 12 or 24 hours, at once.
        function test_format() {
            const page = startPage({ timezone: "Europe/London", networkTime: true });
            const row = find("item-format");
            verify(row.enabled);
            page.clock.setTwentyFourHour(true);
            verify(row.checked);
            compare(find("clockTime").text, Qt.formatTime(page.clock.now, "HH:mm"));
            mouseClick(row);
            verify(!page.clock.twentyFourHour);
            verify(!row.checked);
            verify(/\s(AM|PM)$/i.test(find("clockTime").text), find("clockTime").text);
            // Another program changed it: the switch follows.
            page.clock.setTwentyFourHour(true);
            verify(row.checked);
        }

        function test_automatic() {
            const page = startPage({ timezone: "Europe/London", networkTime: true });
            const row = find("item-automatic");
            mouseClick(row);
            tryVerify(() => find("item-date").visible && find("item-time").visible);
            compare(set("Set").length, 1);
            compare(set("Set")[0][0], "networkTime");
            compare(set("Set")[0][1], false);
            verify(!row.checked);
            const group = find("automaticGroup");
            verify(group.footer.includes(page.clockState.keepsTime ? "by hand" : "switched off"), group.footer);
            // Elsewhere on the row: not the second click of a double click.
            tryCompare(page.system.busy, "length", 0);
            mouseClick(row, 40, 10);
            tryVerify(() => !find("item-date").visible);
            verify(row.checked);
        }

        // Refused, the switch goes back to what is so.
        function test_automatic_refused() {
            const page = startPage({ timezone: "Europe/London", networkTime: true }, true);
            const row = find("item-automatic");
            mouseClick(row);
            tryVerify(() => page.messageAlert.opened);
            compare(page.messageAlert.title, "Could not change how the clock is set");
            verify(row.checked);
            verify(!find("item-date").visible);
        }

        function test_time() {
            const page = startPage({ timezone: "Europe/London", networkTime: false });
            page.clock.setTwentyFourHour(true);
            const row = find("item-time");
            compare(row.value, Qt.formatTime(page.clock.now, "HH:mm"));
            mouseClick(row);
            const sheet = whenOpen(page.timeSheet);
            const hour = find("hour", sheet);
            const minute = find("minute", sheet);
            verify(hour.activeFocus);
            verify(!find("half", sheet).visible);
            sheet.hour = 23;
            sheet.minute = 58;
            compare(hour.shown, "23");
            compare(minute.shown, "58");
            // Up is later, and goes round.
            keyClick(Qt.Key_Up);
            compare(sheet.hour, 0);
            compare(hour.shown, "00");
            keyClick(Qt.Key_Right);
            verify(minute.activeFocus);
            keyClick(Qt.Key_Down);
            compare(sheet.minute, 57);
            mouseClick(find("more", minute));
            compare(sheet.minute, 58);
            keyClick(Qt.Key_Left);
            verify(hour.activeFocus);
            const before = new Date();
            keyClick(Qt.Key_Return);
            verify(!sheet.opened);
            tryVerify(() => set("SetTime").length === 1);
            const asked = new Date(set("SetTime")[0][0] / 1000);
            compare(asked.getHours(), 0);
            compare(asked.getMinutes(), 58);
            compare(asked.getSeconds(), 0);
            compare(asked.toDateString(), before.toDateString());
            verify(row.activeFocus);
        }

        // In 12 hours, morning and afternoon are a column of their own.
        function test_time_in_twelve_hours() {
            const page = startPage({ timezone: "Europe/London", networkTime: false });
            page.clock.setTwentyFourHour(false);
            mouseClick(find("item-time"));
            const sheet = whenOpen(page.timeSheet);
            const hour = find("hour", sheet);
            const half = find("half", sheet);
            verify(half.visible);
            sheet.hour = 0;
            compare(hour.shown, "12");
            compare(half.shown, "AM");
            mouseClick(find("more", half));
            compare(sheet.hour, 12);
            compare(hour.shown, "12");
            compare(half.shown, "PM");
            mouseClick(find("less", hour));
            compare(sheet.hour, 11);
            compare(half.shown, "AM");
            keyClick(Qt.Key_Escape);
            verify(!sheet.opened);
            compare(set("SetTime").length, 0);
            page.clock.setTwentyFourHour(true);
        }

        function test_date() {
            const page = startPage({ timezone: "Europe/London", networkTime: false });
            const row = find("item-date");
            mouseClick(row);
            const sheet = whenOpen(page.dateSheet);
            const day = find("day", sheet);
            const month = find("month", sheet);
            const year = find("year", sheet);
            const today = new Date();
            compare(sheet.day, today.getDate());
            compare(sheet.month, today.getMonth());
            compare(sheet.year, today.getFullYear());
            // The 31st of a month without one is its last day.
            sheet.year = 2027;
            sheet.month = 0;
            sheet.day = 31;
            compare(day.shown, "31");
            verify(month.shown.length > 2);
            mouseClick(find("more", month));
            compare(sheet.month, 1);
            compare(sheet.day, 28);
            mouseClick(find("more", year));
            compare(year.shown, "2028");
            // A leap year: the 29th is there, and after it the 1st.
            mouseClick(find("more", day));
            compare(sheet.day, 29);
            mouseClick(find("more", day));
            compare(sheet.day, 1);
            // A year of the 21st century, as the service takes.
            sheet.year = 2099;
            mouseClick(find("more", year));
            compare(sheet.year, 2099);
            sheet.year = 2028;
            keyClick(Qt.Key_Return);
            tryVerify(() => set("SetTime").length === 1);
            const asked = new Date(set("SetTime")[0][0] / 1000);
            compare(asked.getFullYear(), 2028);
            compare(asked.getMonth(), 1);
            compare(asked.getDate(), 1);
            // The time of day goes on.
            verify(Math.abs(asked.getHours() * 60 + asked.getMinutes()
                            - today.getHours() * 60 - today.getMinutes()) <= 1);
        }

        // With the keyboard alone: Enter opens what a tap opens.
        function test_enter() {
            const page = startPage({ timezone: "Europe/London", networkTime: false });
            for (const [name, sheet] of [["timezone", page.zoneSheet], ["date", page.dateSheet],
                                         ["time", page.timeSheet]]) {
                const row = find("item-" + name);
                row.forceActiveFocus(Qt.TabFocusReason);
                keyClick(Qt.Key_Return);
                tryVerify(() => sheet.opened, 5000, name);
                // Escape clears a search field first, so not with that.
                sheet.reject();
                tryVerify(() => !sheet.opened, 5000, name);
                verify(row.activeFocus, name);
            }
        }

        function test_time_refused() {
            const page = startPage({ timezone: "Europe/London", networkTime: false }, true);
            mouseClick(find("item-time"));
            tryVerify(() => page.timeSheet.opened);
            keyClick(Qt.Key_Return);
            tryVerify(() => page.messageAlert.opened);
            compare(page.messageAlert.title, "Could not set the clock");
        }

        // No service sets the clock: by hand it can still be.
        function test_no_time_service() {
            const page = startPage({ timezone: "Europe/London" });
            verify(page !== null);
            verify(!find("item-automatic").enabled);
            verify(!find("item-automatic").checked);
            compare(find("automaticGroup").footer,
                    "No service that sets the clock from the network is installed.");
            verify(find("item-time").visible);
        }

        // mfruitos-system is not installed: what can be seen is, and why the
        // rest cannot be changed.
        function test_no_system_service() {
            mockBus.removeSystem();
            const page = start("datetime");
            tryCompare(page.system, "missing", true);
            verify(!find("item-timezone").enabled);
            compare(find("item-timezone").value !== "", page.clock.zone !== "");
            verify(!find("item-automatic").enabled);
            verify(!find("item-time").visible);
            verify(find("automaticGroup").footer.includes("not installed"), find("automaticGroup").footer);
            verify(find("item-format").enabled);
        }
    }
}
