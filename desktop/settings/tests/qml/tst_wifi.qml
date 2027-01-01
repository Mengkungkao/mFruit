// The Wi-Fi page with the mouse and the keyboard, against the stand-in
// NetworkManager and mfruitos-system of tst_qml.cpp (mockBus): the value in
// the list, the details of the network joined, turning Wi-Fi off and on,
// joining with a password, a wrong password, a network that hides its name,
// forgetting one, and the country.
import QtQuick
import QtTest
import MFruit
import MFruit.Settings

Item {
    id: root

    width: 760
    height: 720

    readonly property int open: 0
    readonly property int psk: 0x100
    readonly property int enterprise: 0x200

    Component {
        id: settings

        SettingsView {
            anchors.fill: parent
            focus: true
        }
    }

    TestCase {
        name: "Wifi"
        when: windowShown

        property SettingsView view: null

        function find(name) {
            const found = findChild(view, name);
            verify(found !== null, "no " + name);
            return found;
        }

        function type(text) {
            for (const c of text)
                keyClick(c);
        }

        // Settings, opened at path once the stand-ins are set up.
        function start(path) {
            view = createTemporaryObject(settings, root, { startPath: path });
            verify(view !== null);
            tryCompare(view, "settled", true);
            return view.topPage;
        }

        function init() {
            root.width = 760;
            root.height = 720;
            if (typeof mockBus === "undefined" || mockBus === null)
                skip("needs dbus-daemon and python3-dbusmock");
            Theme.reduceMotion = true;
            mockBus.reset();
            mockBus.resetSystem("GB");
        }

        function cleanup() {
            Theme.reduceMotion = false;
        }

        function test_joined_network_in_the_list_and_on_the_page() {
            root.width = 700; // one column
            mockBus.addWifiDevice();
            const home = mockBus.addAccessPoint("AP1", "Home", 70, psk);
            mockBus.addAccessPoint("AP2", "Library", 40, open);
            mockBus.activate(mockBus.addConnection("Con1", "Home"), home);
            start("");
            // Beside Wi-Fi in the list: the network joined.
            tryCompare(find("page-wifi"), "value", "Home");
            mouseClick(find("page-wifi"));
            tryCompare(view, "settled", true);
            const current = find("currentNetwork");
            tryVerify(() => current.visible);
            compare(current.text, "Home");
            verify(findChild(current, "joinedMark").visible);
            verify(findChild(current, "lock").visible);
            // The others in range, not the one joined.
            tryVerify(() => findChild(view.topPage, "network-Library") !== null);
            compare(findChild(view.topPage, "network-Home"), null);
            verify(!findChild(find("network-Library"), "lock").visible);
            // Known.
            verify(find("item-known").visible);
            compare(find("known-Home").value, "Joined");
            // The page scans while it shows.
            verify(view.wifi.active);
            tryVerify(() => mockBus.calls(mockBus.device(), "RequestScan").length > 0);
        }

        // Clicks a row of a sheet, once the sheet is up.
        function press(name) {
            const item = find(name);
            let last = -1;
            tryVerify(() => {
                const before = last;
                last = item.mapToItem(root, 0, 0).y;
                return last === before && last + item.height <= root.height;
            });
            mouseClick(item);
        }

        // The Wi-Fi page joined to Home, on the connection this returns.
        function joinHome() {
            mockBus.addWifiDevice();
            const home = mockBus.addAccessPoint("AP1", "Home", 70, psk);
            const connection = mockBus.addConnection("Con1", "Home");
            mockBus.activate(connection, home);
            mockBus.setAddresses("192.168.1.20", "192.168.1.1", ["192.168.1.1"]);
            start("wifi");
            tryVerify(() => find("currentNetwork").visible);
            tryVerify(() => view.wifi.autoJoin);
            return connection;
        }

        function test_details() {
            const connection = joinHome();
            const page = view.topPage;
            const row = find("currentNetwork");
            const info = findChild(row, "infoButton");
            verify(info.visible);
            // Clear of the lock and the signal, at the row's end.
            const signal = findChild(row, "signal");
            verify(info.mapToItem(row, 0, 0).x >= signal.mapToItem(row, signal.width, 0).x);
            compare(info.Accessible.name, "Details of Home");
            mouseClick(info);
            const sheet = page.networkSheet;
            tryVerify(() => sheet.opened);
            compare(sheet.title, "Home");
            tryCompare(find("networkAddress"), "value", "192.168.1.20");
            compare(find("networkRouter").value, "192.168.1.1");
            compare(find("networkDns").value, "192.168.1.1");
            tryCompare(find("networkBand"), "value", "2.4 GHz");
            tryCompare(find("networkHardwareAddress"), "value", "11:22:33:44:55:66");
            // Auto-Join, off and on.
            const autoJoin = find("networkAutoJoin");
            verify(autoJoin.checked);
            press("networkAutoJoin");
            tryVerify(() => mockBus.settingsOf(connection).includes("connection.autoconnect=false"));
            tryVerify(() => !autoJoin.checked);
            press("networkAutoJoin");
            tryVerify(() => mockBus.settingsOf(connection).includes("connection.autoconnect=true"));
            tryVerify(() => autoJoin.checked);
            // Done, and the keyboard is back where it was.
            keyClick(Qt.Key_Escape);
            verify(!sheet.opened);
            verify(info.activeFocus || row.activeFocus);
        }

        function test_details_auto_join_cancelled() {
            const connection = joinHome();
            mockBus.polkitSays("cancelled");
            mouseClick(findChild(find("currentNetwork"), "infoButton"));
            tryVerify(() => view.topPage.networkSheet.opened);
            const autoJoin = find("networkAutoJoin");
            press("networkAutoJoin");
            tryVerify(() => mockBus.polkitAsked().length === 1);
            // The switch goes back, and nothing is said.
            tryVerify(() => autoJoin.checked);
            wait(200);
            verify(autoJoin.checked);
            verify(!view.topPage.messageAlert.opened);
            compare(mockBus.updates(connection), 0);
        }

        function test_details_with_the_keyboard() {
            joinHome();
            const row = find("currentNetwork");
            find("item-wifi").forceActiveFocus();
            // The row, then its button.
            keyClick(Qt.Key_Tab);
            verify(row.activeFocus);
            keyClick(Qt.Key_Tab);
            const info = findChild(row, "infoButton");
            verify(info.activeFocus);
            keyClick(Qt.Key_Return);
            const sheet = view.topPage.networkSheet;
            verify(sheet.opened);
            // The keyboard starts at Auto-Join: Space turns it off.
            verify(find("networkAutoJoin").activeFocus);
            keyClick(Qt.Key_Space);
            verify(!view.wifi.autoJoin);
            keyClick(Qt.Key_Escape);
            verify(!sheet.opened);
            verify(info.activeFocus);
            // The row does the same.
            row.forceActiveFocus();
            keyClick(Qt.Key_Return);
            verify(sheet.opened);
            keyClick(Qt.Key_Escape);
            verify(row.activeFocus);
        }

        // On a low screen the sheet scrolls, with the keyboard too.
        function test_details_scroll_to_the_keyboard() {
            const height = root.height;
            root.height = 400;
            try {
                joinHome();
                const sheet = view.topPage.networkSheet;
                find("currentNetwork").forceActiveFocus();
                keyClick(Qt.Key_Return);
                tryVerify(() => sheet.opened);
                tryVerify(() => find("networkHardwareAddress").visible);
                const forget = find("networkForget");
                const bottom = () => forget.mapToItem(root, 0, forget.height).y;
                tryVerify(() => sheet.panel.y === sheet.height - sheet.panel.height);
                tryVerify(() => bottom() > root.height);
                for (let i = 0; i < 10 && !forget.activeFocus; ++i)
                    keyClick(Qt.Key_Tab);
                verify(forget.activeFocus);
                tryVerify(() => bottom() <= root.height);
                // And back up.
                for (let i = 0; i < 10 && !find("networkAutoJoin").activeFocus; ++i)
                    keyClick(Qt.Key_Backtab, Qt.ShiftModifier);
                const autoJoin = find("networkAutoJoin");
                verify(autoJoin.activeFocus);
                tryVerify(() => autoJoin.mapToItem(sheet.panel, 0, 0).y >= Theme.space.md + Theme.space.touchTarget);
            } finally {
                root.height = height;
            }
        }

        function test_details_forget() {
            joinHome();
            const page = view.topPage;
            mouseClick(findChild(find("currentNetwork"), "infoButton"));
            tryVerify(() => page.networkSheet.opened);
            const forget = find("networkForget");
            forget.forceActiveFocus();
            keyClick(Qt.Key_Return);
            tryVerify(() => page.forgetAlert.opened);
            compare(page.forgetAlert.title, "Forget \u201cHome\u201d?");
            // Not without being sure: back to the details, and the keyboard with it.
            keyClick(Qt.Key_Escape);
            verify(!page.forgetAlert.opened);
            verify(page.networkSheet.opened);
            verify(forget.activeFocus);
            compare(mockBus.connections().length, 1);
            keyClick(Qt.Key_Return);
            tryVerify(() => page.forgetAlert.opened);
            page.forgetAlert.choose(1);
            tryVerify(() => mockBus.connections().length === 0);
        }

        function test_details_close_when_the_network_goes() {
            joinHome();
            const page = view.topPage;
            mouseClick(findChild(find("currentNetwork"), "infoButton"));
            tryVerify(() => page.networkSheet.opened);
            find("networkForget").forceActiveFocus();
            keyClick(Qt.Key_Return);
            tryVerify(() => page.forgetAlert.opened);
            // Out of range, or forgotten elsewhere.
            mockBus.deviceState(30, 0);
            tryVerify(() => !page.networkSheet.opened);
            verify(!page.forgetAlert.opened);
            // The keyboard is on the page, not on a row that went.
            verify(!find("currentNetwork").visible);
            tryVerify(() => find("item-wifi").activeFocus);
        }

        function test_turn_off_and_on() {
            mockBus.addWifiDevice();
            const home = mockBus.addAccessPoint("AP1", "Home", 70, psk);
            mockBus.addAccessPoint("AP2", "Library", 40, open);
            mockBus.activate(mockBus.addConnection("Con1", "Home"), home);
            const page = start("wifi");
            tryVerify(() => findChild(page, "known-Home") !== null);
            tryCompare(find("known-Home"), "value", "Joined");
            const toggle = find("item-wifi");
            tryVerify(() => toggle.enabled);
            verify(toggle.checked);
            tryVerify(() => find("item-networks").visible);
            mouseClick(toggle);
            tryVerify(() => !mockBus.wirelessEnabled());
            verify(!toggle.checked);
            tryVerify(() => !find("item-networks").visible);
            compare(view.wifi.summary, "Off");
            // Known, but not joined while Wi-Fi is off.
            verify(!find("currentNetwork").visible);
            compare(find("known-Home").value, "");
            // Space, with the keyboard on it.
            toggle.forceActiveFocus();
            keyClick(Qt.Key_Space);
            tryVerify(() => mockBus.wirelessEnabled());
            tryVerify(() => toggle.checked);
            tryVerify(() => find("item-networks").visible);
            verify(page.wifi.enabled);
        }

        function test_join_with_a_password() {
            root.width = 700; // one column
            mockBus.addWifiDevice();
            mockBus.addAccessPoint("AP1", "Home", 80, psk);
            const page = start("wifi");
            tryVerify(() => findChild(page, "network-Home") !== null);
            mouseClick(find("network-Home"));
            const sheet = page.passwordSheet;
            tryVerify(() => sheet.opened);
            compare(find("passwordPrompt").text, "Enter the password for \u201cHome\u201d.");
            const field = find("passwordField");
            verify(field.activeFocus);
            // Too short: Join is greyed out and says why.
            type("short");
            verify(!sheet.doneEnabled);
            verify(find("passwordProblem").visible);
            compare(find("passwordProblem").text, "The password needs at least 8 characters.");
            keyClick(Qt.Key_Return);
            verify(sheet.opened);
            type(" enough");
            verify(sheet.doneEnabled);
            keyClick(Qt.Key_Return);
            verify(!sheet.opened);
            tryCompare(view.wifi, "current", "Home");
            const settings = mockBus.lastAddedSettings();
            verify(settings.includes("802-11-wireless-security.psk=short enough"), settings.join(" "));
            tryVerify(() => find("currentNetwork").visible);
            tryCompare(find("page-wifi"), "value", "Home");
            // Nothing typed stays in the field.
            compare(field.text, "");
        }

        function test_wrong_password_asks_again() {
            mockBus.addWifiDevice();
            mockBus.addAccessPoint("AP1", "Home", 80, psk);
            mockBus.failJoins(7);
            const page = start("wifi");
            tryVerify(() => findChild(page, "network-Home") !== null);
            const row = find("network-Home");
            row.forceActiveFocus();
            keyClick(Qt.Key_Return);
            tryVerify(() => page.passwordSheet.opened);
            type("not the password");
            keyClick(Qt.Key_Return);
            // Asked again, saying the last one did not work.
            tryVerify(() => page.passwordSheet.opened && page.passwordSheet.wrong);
            compare(find("passwordPrompt").text, "The password for \u201cHome\u201d did not work. Try again.");
            verify(find("passwordField").activeFocus);
            // Cancel: nothing joined, nothing saved, the keyboard back on the row.
            keyClick(Qt.Key_Escape);
            verify(!page.passwordSheet.opened);
            tryVerify(() => view.wifi.known.length === 0);
            compare(view.wifi.current, "");
            verify(row.activeFocus);
        }

        function test_other_network() {
            mockBus.addWifiDevice();
            const page = start("wifi");
            tryVerify(() => find("item-networks").visible);
            compare(find("searchingRow").visible, true);
            mouseClick(find("otherNetwork"));
            const sheet = page.hiddenSheet;
            tryVerify(() => sheet.opened);
            verify(find("hiddenName").activeFocus);
            verify(!sheet.doneEnabled);
            type("Attic");
            // WPA2 by default: a password is needed.
            verify(!sheet.doneEnabled);
            find("hiddenPassword").forceActiveFocus();
            type("correct horse");
            verify(sheet.doneEnabled);
            keyClick(Qt.Key_Return);
            verify(!sheet.opened);
            tryVerify(() => mockBus.lastAddedSettings().length > 0);
            const settings = mockBus.lastAddedSettings();
            verify(settings.includes("802-11-wireless.hidden=true"), settings.join(" "));
            verify(settings.includes("802-11-wireless-security.psk=correct horse"), settings.join(" "));
        }

        // The on-screen keyboard leaves little of a small screen: the field
        // typed into is in sight, in a window that gets smaller under it too.
        function test_the_field_typed_into_stays_in_sight_data() {
            return [{ tag: "the 7-inch touch screen", width: 800, height: 220 },
                    { tag: "a small one on its side", width: 640, height: 200 },
                    { tag: "upright", width: 480, height: 330 }];
        }

        function test_the_field_typed_into_stays_in_sight(data) {
            mockBus.addWifiDevice();
            const page = start("wifi");
            tryVerify(() => find("item-networks").visible);
            page.openHidden(find("otherNetwork"));
            tryVerify(() => page.hiddenSheet.opened);
            const inSight = name => {
                const field = find(name);
                const form = find("hiddenForm");
                const top = field.mapToItem(form, 0, 0).y;
                return top >= 0 && top + field.height <= form.height
                    && form.mapToItem(view, 0, form.height).y <= view.height + 0.5;
            };
            find("hiddenPassword").forceActiveFocus();
            root.width = data.width;
            root.height = data.height;
            tryVerify(() => inSight("hiddenPassword"));
            find("hiddenName").forceActiveFocus();
            tryVerify(() => inSight("hiddenName"));
            find("hiddenPassword").forceActiveFocus();
            tryVerify(() => inSight("hiddenPassword"));
            // With the keyboard gone, all of it is there.
            root.height = 720;
            tryVerify(() => find("hiddenForm").contentY === 0);
        }

        function test_an_open_network_needs_no_password() {
            mockBus.addWifiDevice();
            mockBus.addAccessPoint("AP1", "Library", 60, open);
            const page = start("wifi");
            tryVerify(() => findChild(page, "network-Library") !== null);
            mouseClick(find("network-Library"));
            verify(!page.passwordSheet.opened);
            tryCompare(view.wifi, "current", "Library");
        }

        function test_what_cannot_be_joined_says_why() {
            mockBus.addWifiDevice();
            mockBus.addAccessPoint("AP1", "Office", 60, enterprise);
            mockBus.addAccessPoint("AP2", "Library", 60, open);
            const page = start("wifi");
            tryVerify(() => findChild(page, "network-Office") !== null);
            mouseClick(find("network-Office"));
            tryVerify(() => page.messageAlert.opened);
            compare(page.messageAlert.title, "Could not join \u201cOffice\u201d");
            verify(page.messageAlert.message.includes("user name"), page.messageAlert.message);
            keyClick(Qt.Key_Return);
            verify(!page.messageAlert.opened);
            // NetworkManager says no, as polkit does for someone who is not
            // an administrator.
            mockBus.refuseJoins();
            mouseClick(find("network-Library"));
            tryVerify(() => page.messageAlert.opened);
            compare(page.messageAlert.message, "Only an administrator can change the network settings.");
        }

        function test_forget() {
            mockBus.addWifiDevice();
            mockBus.addAccessPoint("AP1", "Home", 80, psk);
            mockBus.addConnection("Con1", "Home");
            const page = start("wifi/known");
            tryVerify(() => findChild(page, "known-Home") !== null);
            mouseClick(find("known-Home"));
            const alert = page.forgetAlert;
            tryVerify(() => alert.opened);
            compare(alert.title, "Forget \u201cHome\u201d?");
            // Cancel first: nothing goes.
            keyClick(Qt.Key_Escape);
            verify(!alert.opened);
            compare(mockBus.connections().length, 1);
            mouseClick(find("known-Home"));
            tryVerify(() => alert.opened);
            alert.choose(1);
            tryVerify(() => mockBus.connections().length === 0);
            tryVerify(() => !find("item-known").visible);
        }

        function test_country() {
            const page = start("wifi/country");
            tryCompare(page, "highlightedItem", "country");
            const row = find("item-country");
            tryCompare(row, "value", page.countries.name("GB"));
            verify(row.enabled);
            mouseClick(row);
            const sheet = page.countrySheet;
            tryVerify(() => sheet.opened);
            // The country set is ticked.
            verify(findChild(sheet, "country-GB").checked);
            verify(!find("countrySearch").activeFocus);
            type("austral");
            verify(find("countrySearch").activeFocus);
            const list = find("countryList");
            compare(list.count, 1);
            keyClick(Qt.Key_Return);
            verify(!sheet.opened);
            tryCompare(page, "country", "AU");
            tryCompare(row, "value", "Australia");
            const calls = mockBus.systemCalls("Set");
            compare(calls.length, 1);
            compare(calls[0][0], "wifiCountry");
            compare(calls[0][1], "AU");
            verify(row.activeFocus);
        }

        function test_country_refused() {
            mockBus.resetSystem("GB", true);
            const page = start("wifi");
            const row = find("item-country");
            tryVerify(() => row.enabled);
            mouseClick(row);
            tryVerify(() => page.countrySheet.opened);
            type("new zealand");
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Return);
            tryVerify(() => page.messageAlert.opened);
            compare(page.messageAlert.title, "Could not change the Wi-Fi country");
            compare(page.messageAlert.message, "Only an administrator can change this.");
            compare(page.country, "GB");
        }

        function test_no_wifi() {
            root.width = 700; // one column
            const page = start("wifi");
            tryVerify(() => view.wifi.available);
            const toggle = find("item-wifi");
            verify(!toggle.enabled);
            verify(!find("item-networks").visible);
            compare(find("page-wifi").value, "");
            verify(page !== null);
        }
    }
}
