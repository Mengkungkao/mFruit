// The Bluetooth page with the mouse and the keyboard, against the stand-in
// BlueZ of tst_qml.cpp (mockBluez): the value in the list, turning Bluetooth
// off and on, connecting, a device's details, forgetting it, and pairing
// with each kind of code.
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
        name: "Bluetooth"
        when: windowShown

        property SettingsView view: null
        property string adapter: ""
        // The device that pair() taps.
        property string thing: ""

        function find(name) {
            const found = findChild(view, name);
            verify(found !== null, "no " + name);
            return found;
        }

        function type(text) {
            for (const c of text)
                keyClick(c);
        }

        // A click on something in a sheet, once the sheet has come to rest.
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

        // Settings, opened at path once the stand-ins are set up.
        function start(path) {
            view = createTemporaryObject(settings, root, { startPath: path });
            verify(view !== null);
            tryCompare(view, "settled", true);
            return view.topPage;
        }

        // The page with a nearby device, tapped to pair it as kind says.
        function pair(kind) {
            thing = mockBluez.addDevice(adapter, "Thing");
            mockBluez.setPairing(kind);
            const page = start("bluetooth");
            tryVerify(() => findChild(page, "nearby-Thing") !== null);
            tryVerify(() => view.bluetooth.discovering);
            mouseClick(find("nearby-Thing"));
            return page;
        }

        function init() {
            root.width = 760;
            if (typeof mockBluez === "undefined" || mockBluez === null)
                skip("needs dbus-daemon and python3-dbusmock");
            Theme.reduceMotion = true;
            mockBluez.stop();
            mockBluez.reset();
            verify(mockBluez.start());
            adapter = mockBluez.addAdapter();
        }

        function cleanup() {
            Theme.reduceMotion = false;
        }

        function test_devices_in_the_list_and_on_the_page() {
            root.width = 700; // one column
            const keyboard = mockBluez.addDevice(adapter, "Keyboard", { Paired: true, Connected: true });
            mockBluez.setBattery(keyboard, 80);
            mockBluez.addDevice(adapter, "Speaker", { Paired: true });
            mockBluez.addDevice(adapter, "Phone");
            mockBluez.addDevice(adapter, "");
            start("");
            // Beside Bluetooth in the list: what is connected.
            tryCompare(find("page-bluetooth"), "value", "Keyboard");
            verify(!view.bluetooth.discovering);
            mouseClick(find("page-bluetooth"));
            tryCompare(view, "settled", true);
            tryVerify(() => findChild(view.topPage, "nearby-Phone") !== null);
            verify(find("item-devices").visible);
            compare(find("device-Keyboard").value, "Connected \u00b7 80%");
            compare(find("device-Speaker").value, "Not Connected");
            verify(find("item-nearby").visible);
            compare(find("nearby-Phone").value, "");
            compare(view.bluetooth.nearby.count, 1);
            verify(!find("noneNearby").visible);
            // It looks for devices while the page shows, and not after.
            tryVerify(() => view.bluetooth.discovering);
            verify(find("searching").visible);
            keyClick(Qt.Key_Escape);
            tryVerify(() => !view.bluetooth.discovering);
        }

        // The page with a speaker connected, and its Search for Devices.
        function startWithSound() {
            thing = mockBluez.addDevice(adapter, "Speaker", { Paired: true, Connected: true });
            mockBluez.setSound(thing, true);
            mockBluez.addDevice(adapter, "Phone");
            const page = start("bluetooth");
            tryVerify(() => find("searchButton").visible);
            return page;
        }

        // While a speaker is connected, looking for devices waits for a tap,
        // and asks first.
        function test_search_with_a_speaker_connected() {
            const page = startWithSound();
            const search = find("searchButton");
            const alert = page.searchAlert;
            compare(search.text, "Search for Devices");
            verify(!view.bluetooth.discovering);
            verify(!find("searching").visible);
            verify(!find("noneNearby").visible);
            verify(find("nearbyList").footer.includes("break"), find("nearbyList").footer);
            mouseClick(search);
            verify(alert.opened);
            compare(alert.title, "Search for devices?");
            compare(alert.message, "The sound on Speaker will break up for about 10 seconds.");
            // Nothing before the answer, nor after Cancel.
            wait(100);
            compare(mockBluez.calls(), []);
            alert.choose(0);
            verify(!alert.opened);
            wait(100);
            compare(mockBluez.calls(), []);
            tryVerify(() => search.activeFocus);
            // Search.
            mouseClick(search);
            alert.choose(1);
            tryVerify(() => view.bluetooth.discovering);
            compare(search.text, "Searching\u2026");
            verify(find("searching").visible);
            verify(search.activeFocus);
            // Under way, a tap neither asks again nor makes it longer.
            mouseClick(search);
            verify(!alert.opened);
            // The speaker is off: as without one.
            mockBluez.setSound(thing, false);
            tryVerify(() => !search.visible);
            verify(view.bluetooth.discovering);
            verify(!find("nearbyList").footer.includes("break"));
        }

        function test_search_with_a_speaker_with_the_keyboard() {
            const page = startWithSound();
            const search = find("searchButton");
            search.forceActiveFocus();
            keyClick(Qt.Key_Return);
            verify(page.searchAlert.opened);
            keyClick(Qt.Key_Escape);
            verify(!page.searchAlert.opened);
            // The page is still there, with the keyboard where it was.
            compare(view.topPage, page);
            verify(search.activeFocus);
            verify(!view.bluetooth.discovering);
            keyClick(Qt.Key_Return);
            verify(page.searchAlert.opened);
            keyClick(Qt.Key_Return);
            verify(!page.searchAlert.opened);
            tryVerify(() => view.bluetooth.discovering);
        }

        // The speaker goes while the question shows: there is nothing to ask.
        function test_speaker_goes_during_the_question() {
            const page = startWithSound();
            mouseClick(find("searchButton"));
            verify(page.searchAlert.opened);
            mockBluez.setSound(thing, false);
            tryVerify(() => !page.searchAlert.opened);
            tryVerify(() => view.bluetooth.discovering);
        }

        function test_turn_off_and_on() {
            root.width = 700; // one column
            mockBluez.addDevice(adapter, "Speaker", { Paired: true });
            start("bluetooth");
            const toggle = find("item-bluetooth");
            tryVerify(() => toggle.enabled);
            verify(toggle.checked);
            tryVerify(() => find("item-devices").visible);
            compare(find("noneNearby").text, "Looking for devices\u2026");
            mouseClick(toggle);
            tryVerify(() => !mockBluez.adapterProperty(adapter, "Powered"));
            verify(!toggle.checked);
            tryVerify(() => !find("item-devices").visible);
            verify(!find("item-nearby").visible);
            compare(find("page-bluetooth").value, "Off");
            // Space, with the keyboard on it.
            toggle.forceActiveFocus();
            keyClick(Qt.Key_Space);
            tryVerify(() => mockBluez.adapterProperty(adapter, "Powered"));
            tryVerify(() => toggle.checked);
            tryVerify(() => find("item-nearby").visible);
        }

        function test_turning_on_fails() {
            mockBluez.setAdapter(adapter, "Powered", false);
            mockBluez.fail("Set", "org.bluez.Error.Failed", "Failed");
            const page = start("bluetooth");
            const toggle = find("item-bluetooth");
            tryVerify(() => toggle.enabled && !toggle.checked);
            mouseClick(toggle);
            tryVerify(() => page.messageAlert.opened);
            compare(page.messageAlert.title, "Bluetooth");
            compare(page.messageAlert.message, "Bluetooth did not turn on. Try again.");
            // The switch shows what BlueZ says again.
            tryVerify(() => !toggle.checked);
        }

        function test_no_bluetooth_data() {
            return [
                { tag: "no adapter", running: true, footer: "This computer has no Bluetooth." },
                { tag: "no BlueZ", running: false,
                  footer: "The Bluetooth service is not running, so Settings cannot reach the Bluetooth." }
            ];
        }

        function test_no_bluetooth(data) {
            root.width = 700; // one column
            mockBluez.stop();
            mockBluez.reset();
            if (data.running)
                verify(mockBluez.start());
            start("bluetooth");
            tryCompare(view.bluetooth, "available", data.running);
            tryCompare(find("bluetoothList"), "footer", data.footer);
            verify(!find("item-bluetooth").enabled);
            verify(!find("item-devices").visible);
            verify(!find("item-nearby").visible);
            compare(find("page-bluetooth").value, "");
        }

        function test_connect_with_a_tap() {
            const speaker = mockBluez.addDevice(adapter, "Speaker", { Paired: true });
            mockBluez.holdCall("Connect");
            const page = start("bluetooth");
            tryVerify(() => findChild(page, "device-Speaker") !== null);
            const row = find("device-Speaker");
            mouseClick(row, 40, row.height / 2);
            compare(row.value, "Connecting\u2026");
            verify(findChild(row, "busySpinner").visible);
            tryVerify(() => mockBluez.calls().includes("Connect " + speaker));
            mockBluez.release();
            tryCompare(row, "value", "Connected");
            verify(!findChild(row, "busySpinner").visible);
            verify(!page.deviceSheet.opened);
            // Tapped once it is connected: its details.
            mouseClick(row, 40, row.height / 2);
            tryVerify(() => page.deviceSheet.opened);
        }

        function test_connecting_fails() {
            mockBluez.addDevice(adapter, "Speaker", { Paired: true });
            mockBluez.fail("Connect", "org.bluez.Error.Failed", "br-connection-page-timeout");
            const page = start("bluetooth");
            tryVerify(() => findChild(page, "device-Speaker") !== null);
            const row = find("device-Speaker");
            row.forceActiveFocus();
            keyClick(Qt.Key_Return);
            tryVerify(() => page.messageAlert.opened);
            compare(page.messageAlert.title, "Connection Unsuccessful");
            compare(page.messageAlert.message, "\u201cSpeaker\u201d did not answer. Make sure it is on and nearby.");
            keyClick(Qt.Key_Return);
            verify(!page.messageAlert.opened);
            verify(row.activeFocus);
        }

        function test_details_and_disconnect() {
            const keyboard = mockBluez.addDevice(adapter, "Keyboard", { Paired: true, Connected: true });
            mockBluez.setBattery(keyboard, 80);
            const page = start("bluetooth");
            tryVerify(() => findChild(page, "device-Keyboard") !== null);
            const row = find("device-Keyboard");
            mouseClick(findChild(row, "infoButton"));
            const sheet = page.deviceSheet;
            tryVerify(() => sheet.opened);
            compare(sheet.title, "Keyboard");
            compare(find("deviceStatus").value, "Connected");
            compare(find("deviceBattery").value, "80%");
            verify(find("deviceBattery").visible);
            compare(find("deviceConnect").text, "Disconnect");
            press("deviceConnect");
            tryVerify(() => mockBluez.calls().includes("Disconnect " + keyboard));
            tryCompare(find("deviceStatus"), "value", "Not Connected");
            compare(find("deviceConnect").text, "Connect");
            verify(!find("deviceBattery").visible);
            verify(sheet.opened);
            // Done, and the keyboard is back where it was.
            keyClick(Qt.Key_Escape);
            verify(!sheet.opened);
            verify(row.activeFocus || findChild(row, "infoButton").activeFocus);
        }

        function test_details_with_the_keyboard() {
            mockBluez.addDevice(adapter, "Keyboard", { Paired: true });
            const page = start("bluetooth");
            tryVerify(() => findChild(page, "device-Keyboard") !== null);
            const row = find("device-Keyboard");
            row.forceActiveFocus();
            keyClick(Qt.Key_Tab);
            const info = findChild(row, "infoButton");
            verify(info.activeFocus);
            keyClick(Qt.Key_Return);
            verify(page.deviceSheet.opened);
            // Only its details: the row was not pressed as well.
            compare(mockBluez.calls().filter(c => c.startsWith("Connect ")).length, 0);
        }

        function test_forget() {
            const speaker = mockBluez.addDevice(adapter, "Speaker", { Paired: true });
            const page = start("bluetooth");
            tryVerify(() => findChild(page, "device-Speaker") !== null);
            mouseClick(findChild(find("device-Speaker"), "infoButton"));
            tryVerify(() => page.deviceSheet.opened);
            press("deviceForget");
            tryVerify(() => page.forgetAlert.opened);
            compare(page.forgetAlert.title, "Forget \u201cSpeaker\u201d?");
            // Not without being sure.
            keyClick(Qt.Key_Escape);
            verify(!page.forgetAlert.opened);
            verify(mockBluez.hasDevice(speaker));
            verify(page.deviceSheet.opened);
            press("deviceForget");
            tryVerify(() => page.forgetAlert.opened);
            page.forgetAlert.choose(1);
            tryVerify(() => !mockBluez.hasDevice(speaker));
            tryVerify(() => !page.deviceSheet.opened);
            tryVerify(() => !find("item-devices").visible);
        }

        function test_device_goes_while_its_details_show() {
            const speaker = mockBluez.addDevice(adapter, "Speaker", { Paired: true });
            const page = start("bluetooth");
            tryVerify(() => findChild(page, "device-Speaker") !== null);
            mouseClick(findChild(find("device-Speaker"), "infoButton"));
            tryVerify(() => page.deviceSheet.opened);
            press("deviceForget");
            tryVerify(() => page.forgetAlert.opened);
            // Forgotten elsewhere.
            mockBluez.removeDevice(speaker);
            tryVerify(() => !page.deviceSheet.opened);
            verify(!page.forgetAlert.opened);
        }

        function test_pair() {
            const page = pair("works");
            tryVerify(() => findChild(page, "device-Thing") !== null);
            tryCompare(find("device-Thing"), "value", "Connected");
            tryVerify(() => find("noneNearby").visible);
            verify(!page.messageAlert.opened);
            verify(!page.codeSheet.opened);
        }

        function test_pair_with_a_code_to_type() {
            const page = pair("type");
            const sheet = page.codeSheet;
            tryVerify(() => sheet.opened);
            compare(find("codeText").text, "Type this code on \u201cThing\u201d, then press Return or Enter there.");
            compare(sheet.code, "004242");
            compare(find("code").Accessible.name, "0 0 4 2 4 2");
            // Nothing to press here but Cancel.
            compare(sheet.doneText, "");
            // The keys typed there light up here.
            verify(Qt.colorEqual(findChild(sheet, "digit0").color, Theme.color.label));
            mockBluez.typed(2);
            tryCompare(sheet, "typed", 2);
            verify(Qt.colorEqual(findChild(sheet, "digit1").color, Theme.color.accent));
            verify(Qt.colorEqual(findChild(sheet, "digit2").color, Theme.color.label));
            mockBluez.finishPairing();
            tryVerify(() => !sheet.opened);
            tryVerify(() => findChild(page, "device-Thing") !== null);
        }

        function test_compare_codes() {
            const page = pair("compare");
            const sheet = page.codeSheet;
            tryVerify(() => sheet.opened);
            compare(find("codeText").text, "Does \u201cThing\u201d show this code?");
            compare(sheet.code, "004242");
            compare(sheet.doneText, "Pair");
            keyClick(Qt.Key_Return);
            verify(!sheet.opened);
            tryVerify(() => findChild(page, "device-Thing") !== null);
            compare(mockBluez.answer(), "yes");
        }

        function test_codes_differ() {
            const page = pair("compare");
            tryVerify(() => page.codeSheet.opened);
            keyClick(Qt.Key_Escape);
            verify(!page.codeSheet.opened);
            tryCompare(view.bluetooth, "busy", false);
            compare(mockBluez.answer(), "org.bluez.Error.Rejected");
            compare(find("nearby-Thing").value, "");
            verify(!page.messageAlert.opened);
            // Settings still shows the page: Escape was the sheet's.
            compare(view.topPage, page);
        }

        function test_pin() {
            const page = pair("pin");
            const sheet = page.pinSheet;
            tryVerify(() => sheet.opened);
            compare(find("pinText").text, "Enter the PIN of \u201cThing\u201d. It is often in its manual; "
                    + "many use 0000 or 1234.");
            verify(find("pinField").activeFocus);
            verify(!sheet.doneEnabled);
            type("0000");
            verify(sheet.doneEnabled);
            keyClick(Qt.Key_Return);
            verify(!sheet.opened);
            tryVerify(() => findChild(page, "device-Thing") !== null);
            compare(mockBluez.answer(), "0000");
            // Nothing typed stays in the field.
            compare(find("pinField").text, "");
        }

        function test_number_the_device_shows() {
            const page = pair("number");
            const sheet = page.pinSheet;
            tryVerify(() => sheet.opened);
            compare(find("pinText").text, "Enter the code that \u201cThing\u201d shows.");
            type("12x");
            verify(!sheet.doneEnabled);
            verify(find("pinProblem").visible);
            compare(find("pinProblem").text, "This code is a number of up to 6 digits.");
            keyClick(Qt.Key_Backspace);
            verify(sheet.doneEnabled);
            keyClick(Qt.Key_Return);
            tryVerify(() => findChild(page, "device-Thing") !== null);
            compare(mockBluez.answer(), "12");
        }

        function test_pairing_fails() {
            const page = pair("type");
            tryVerify(() => page.codeSheet.opened);
            mockBluez.failPairing("org.bluez.Error.AuthenticationFailed", "Authentication Failed");
            tryVerify(() => page.messageAlert.opened);
            verify(!page.codeSheet.opened);
            compare(page.messageAlert.title, "Pairing Unsuccessful");
            compare(page.messageAlert.message,
                    "The code was not right, or \u201cThing\u201d turned the pairing down. Try again.");
            keyClick(Qt.Key_Escape);
            verify(!page.messageAlert.opened);
            verify(find("nearby-Thing").activeFocus);
        }

        function test_device_goes_while_its_code_shows() {
            const page = pair("type");
            tryVerify(() => page.codeSheet.opened);
            mockBluez.removeDevice(thing);
            mockBluez.failPairing("org.bluez.Error.ConnectionAttemptFailed", "Page Timeout");
            tryVerify(() => !page.codeSheet.opened);
            tryVerify(() => page.messageAlert.opened);
        }

        function test_leaving_the_page_cancels_the_pairing() {
            root.width = 700; // one column
            const page = pair("compare");
            tryVerify(() => page.codeSheet.opened);
            view.navigator.back();
            tryCompare(view, "topPage", view.rootPage);
            tryCompare(view.bluetooth, "busy", false);
            compare(mockBluez.answer(), "org.bluez.Error.Rejected");
        }
    }
}
