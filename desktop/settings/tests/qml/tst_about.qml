// The About page with the mouse and the keyboard: what computer this is,
// from files of the tests' own (mockComputer), its name and what the
// firmware says about power and heat, against a stand-in for mfruitos-system
// on a private bus (mockBus of tst_qml.cpp).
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
        name: "About"
        when: windowShown

        property SettingsView view: null

        function find(name, parent) {
            const found = findChild(parent ?? view, name);
            verify(found !== null, "no " + name);
            return found;
        }

        function start(path) {
            view = createTemporaryObject(settings, root, { startPath: path ?? "about" });
            verify(view !== null);
            tryCompare(view, "settled", true);
            const page = view.topPage;
            page.computer.root = mockComputer.root;
            return page;
        }

        // The page, once mfruitos-system answered.
        function startPage(deny) {
            mockBus.configureSystem({ hostname: "kitchen" }, deny ?? false);
            const page = start();
            tryCompare(page.system, "available", true);
            tryCompare(find("item-name"), "value", "kitchen");
            return page;
        }

        function openName(page) {
            mouseClick(find("item-name"));
            const sheet = page.nameSheet;
            tryVerify(() => sheet.opened && sheet.panel.y + sheet.panel.height < view.height + 1);
            tryVerify(() => find("nameField").activeFocus);
            return sheet;
        }

        function type(text) {
            for (const letter of text)
                keyClick(letter);
        }

        function init() {
            if (!mockBus)
                skip("needs dbus-daemon and python3-dbusmock");
            Theme.reduceMotion = true;
            mockComputer.reset();
        }

        function cleanupTestCase() {
            if (mockBus)
                mockBus.resetSystem("GB");
        }

        function test_shown() {
            const page = startPage();
            compare(find("item-model").value, "Raspberry Pi 4 Model B Rev 1.5");
            compare(find("item-memory").value, "4 GB");
            compare(find("item-version").value, "0.1 (Acerola)");
            verify(find("item-kernel").value !== "");
            compare(find("item-kernel").value, page.computer.kernel);
            compare(find("item-temperature").value, "48 \u00b0C");
            tryCompare(find("item-throttling"), "value", "None");
            compare(find("healthGroup").footer, "");
            verify(!page.restartBar.shown);
            verify(find("item-name").activeFocus);
        }

        // It is looked at again while the page is open.
        function test_health_follows() {
            const page = startPage();
            const row = find("item-throttling");
            tryCompare(row, "value", "None");
            mockComputer.setTemperature(82000);
            mockBus.setThrottled(0x80008);
            tryCompare(find("item-temperature"), "value", "82 \u00b0C", 8000);
            tryCompare(row, "value", "Now", 8000);
            verify(find("healthGroup").footer.includes("hot"), find("healthGroup").footer);
            page.look();
            mockBus.setThrottled(0x50000);
            page.look();
            tryCompare(row, "value", "Earlier", 8000);
            verify(find("healthGroup").footer.includes("power supply"), find("healthGroup").footer);
            compare(row.Accessible.name, "Throttling: Earlier");
        }

        function test_not_a_raspberry_pi() {
            const page = startPage();
            mockBus.setThrottled(-1);
            page.look();
            tryCompare(find("item-throttling"), "value", "Not Available");
            compare(find("healthGroup").footer, "");
        }

        function test_new_name() {
            const page = startPage();
            const sheet = openName(page);
            compare(find("nameField").text, "kitchen");
            // Nothing new to save yet.
            verify(!sheet.doneEnabled);
            // What is there is selected: typing replaces it.
            type("Attic-2");
            compare(find("nameField").text, "Attic-2");
            verify(sheet.doneEnabled);
            keyClick(Qt.Key_Return);
            tryVerify(() => !sheet.opened);
            tryCompare(find("item-name"), "value", "Attic-2");
            compare(mockBus.systemCalls("Set"), [["hostname", "Attic-2"]]);
            tryCompare(page.restartBar, "shown", true);
            compare(page.restartBar.row.subtitle, "The name changes when the computer restarts.");
            // The row takes the keyboard again once the service has answered,
            // which can be a moment after it said what changed.
            tryVerify(() => find("item-name").activeFocus);
        }

        function test_a_name_that_cannot_be() {
            const page = startPage();
            const sheet = openName(page);
            const problem = find("nameProblem");
            verify(!problem.visible);
            type("my pi");
            verify(!sheet.doneEnabled);
            verify(problem.visible);
            verify(problem.text.includes("hyphens"), problem.text);
            keyClick(Qt.Key_Return);
            verify(sheet.opened);
            keyClick(Qt.Key_Escape);
            tryVerify(() => !sheet.opened);
            compare(mockBus.systemCalls("Set"), []);
            compare(find("item-name").value, "kitchen");
            verify(find("item-name").activeFocus);
            // The next time starts from the name again.
            openName(page);
            compare(find("nameField").text, "kitchen");
        }

        function test_refused() {
            const page = startPage(true);
            openName(page);
            type("attic");
            keyClick(Qt.Key_Return);
            tryVerify(() => page.messageAlert.opened);
            compare(page.messageAlert.title, "Could not change the name");
            compare(page.messageAlert.message, "Only an administrator can change this.");
            keyClick(Qt.Key_Return);
            tryVerify(() => !page.messageAlert.opened);
            compare(find("item-name").value, "kitchen");
            verify(find("item-name").activeFocus);
            verify(!page.restartBar.shown);
        }

        function test_keyboard() {
            const page = startPage();
            keyClick(Qt.Key_Return);
            tryVerify(() => page.nameSheet.opened);
            keyClick(Qt.Key_Escape);
            tryVerify(() => !page.nameSheet.opened);
            for (const name of ["model", "memory", "version", "kernel", "temperature", "throttling"]) {
                keyClick(Qt.Key_Tab);
                verify(find("item-" + name).activeFocus, name);
            }
        }

        // From search, or mfruit-settings about/temperature.
        function test_opened_at_a_setting() {
            mockBus.configureSystem({ hostname: "kitchen" }, false);
            const page = start("about/temperature");
            tryCompare(page, "highlightedItem", "temperature");
        }

        function test_without_the_service() {
            mockBus.removeSystem();
            const page = start();
            tryCompare(page.system, "missing", true);
            // The name it has now is still known.
            compare(find("item-name").value, page.computer.hostName);
            verify(!find("item-name").enabled);
            compare(find("item-throttling").value, "Not Available");
            compare(find("item-memory").value, "4 GB");
            verify(find("computerGroup").footer.includes("is not installed"), find("computerGroup").footer);
        }
    }
}
