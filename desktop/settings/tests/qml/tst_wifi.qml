// The Wi-Fi page with the mouse and the keyboard, against the stand-in
// NetworkManager and mfruitos-system of tst_qml.cpp (mockBus): the value in
// the list, turning Wi-Fi off and on, joining with a password, a wrong
// password, a network that hides its name, forgetting one, and the country.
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
            verify(find("countrySearch").activeFocus);
            type("austral");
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
