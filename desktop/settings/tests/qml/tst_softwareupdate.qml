// The Software Update page with the mouse and the keyboard, against a
// stand-in for PackageKit on a private bus (mockPackageKit of tst_qml.cpp):
// looking, what there is, installing with how far it is, stopping, what has
// to go, what goes wrong, and restarting.
import QtQuick
import QtTest
import MFruit
import MFruit.Settings

Item {
    id: root

    width: 760
    height: 1100

    Component {
        id: settings

        SettingsView {
            anchors.fill: parent
            focus: true
        }
    }

    TestCase {
        name: "SoftwareUpdate"
        when: windowShown

        property SettingsView view: null

        function initTestCase() {
            if (mockPackageKit === null)
                skip("needs dbus-daemon and python3-dbusmock");
            verify(mockPackageKit.start());
        }

        function init() {
            root.width = 760;
            Theme.reduceMotion = true;
            mockPackageKit.reset();
            mockBus.configureSystem({ hostname: "kitchen", i2c: false });
        }

        function find(name) {
            const found = findChild(view, name);
            verify(found !== null, "no " + name);
            return found;
        }

        function start(path) {
            view = createTemporaryObject(settings, root, { startPath: path });
            verify(view !== null);
            tryCompare(view, "settled", true);
            return view.topPage;
        }

        function status() {
            return find("updateStatus").text;
        }

        // The page, with the updates given to the stand-in found.
        function startWithUpdates() {
            const page = start("software-update");
            tryVerify(() => status().endsWith("Available"));
            return page;
        }

        // Never twice at one place, which would be a double click.
        property int clicks: 0

        function click(name) {
            const item = find(name);
            clicks += 1;
            mouseClick(item, 60 + 40 * (clicks % 5), item.height / 2);
        }

        // Its cancel button (0) or the other one (1), with the keyboard.
        function answer(alert, index) {
            tryVerify(() => alert.opened);
            keyClick(index === 0 ? Qt.Key_Escape : Qt.Key_Return);
            tryVerify(() => !alert.opened);
        }

        function test_up_to_date() {
            const page = start("software-update");
            tryCompare(find("updateStatus"), "text", "mFruit OS Is Up to Date");
            verify(!find("updateList").visible);
            verify(!find("removalList").visible);
            verify(!find("updateProgress").visible);
            verify(!page.restartBar.shown);
            const button = find("item-check");
            compare(button.text, "Check for Updates");
            compare(mockPackageKit.calls(), ["RefreshCache", "GetUpdates"]);
            // Again, with the keyboard, which starts there.
            tryCompare(button, "activeFocus", true);
            keyClick(Qt.Key_Return);
            tryVerify(() => mockPackageKit.calls().length === 4);
            tryCompare(find("updateStatus"), "text", "mFruit OS Is Up to Date");
        }

        function test_checking() {
            mockPackageKit.hold("RefreshCache");
            start("software-update");
            compare(status(), "Checking for Updates\u2026");
            verify(!find("item-check").enabled);
            const progress = find("updateProgress");
            verify(progress.visible);
            verify(!progress.known);
            tryVerify(() => mockPackageKit.holding());
            mockPackageKit.step(25, 50, true);
            tryCompare(progress, "progress", 0.5);
            fuzzyCompare(progress.filled, 0.5, 0.01);
            mockPackageKit.finish();
            tryCompare(find("updateStatus"), "text", "mFruit OS Is Up to Date");
            verify(!progress.visible);
        }

        function test_lists_and_installs() {
            mockPackageKit.addUpdate("chromium", "1:143.0-1", "web browser");
            mockPackageKit.addUpdate("mfruitos-shell", "0.20", "The desktop of mFruit OS");
            mockPackageKit.setDownloadSize(84400000);
            const page = startWithUpdates();
            compare(status(), "2 Updates Available");
            compare(find("updateStatus").subtitle, "84 MB to download");
            verify(find("updateList").visible);
            compare(find("update-chromium").subtitle, "143.0-1 \u00B7 web browser");
            // The rows are put in their places with the next frame.
            tryVerify(() => find("update-mfruitos-shell").y < find("update-chromium").y);
            compare(find("item-check").text, "Update Now");

            mockPackageKit.hold("UpdatePackages");
            click("item-check");
            compare(status(), "Preparing\u2026");
            // Nothing to stop yet.
            verify(!find("item-check").visible);
            tryVerify(() => mockPackageKit.holding());
            mockPackageKit.step(8, 45, true, "chromium");
            tryCompare(find("updateStatus"), "text", "Downloading\u2026");
            tryCompare(find("updateStatus"), "subtitle", "45% \u00B7 chromium");
            compare(find("updateProgress").progress, 0.45);
            compare(find("item-check").text, "Stop");
            mockPackageKit.step(9, 10, false, "mfruitos-shell");
            tryCompare(find("updateStatus"), "text", "Installing\u2026");
            verify(!find("item-check").visible);
            verify(!page.restartBar.shown);
            mockPackageKit.finish();
            tryCompare(find("updateStatus"), "text", "2 Packages Updated");
            verify(!find("updateList").visible);
            // The desktop is one of them.
            tryCompare(page.restartBar, "shown", true);
            compare(page.restartBar.row.subtitle, "The updates take effect when the computer restarts.");
            // The keyboard is where it was before the row went away.
            tryCompare(find("item-check"), "activeFocus", true);
            keyClick(Qt.Key_Tab);
            verify(page.restartBar.row.activeFocus);
            mouseClick(page.restartBar.row);
            answer(page.restartAlert, 1);
            tryVerify(() => mockBus.systemCalls("Reboot").length === 1);
        }

        function test_restart_refused() {
            mockPackageKit.setFiles(true, -1);
            mockBus.refuseRestart();
            const page = start("software-update");
            tryCompare(page.restartBar, "shown", true);
            mouseClick(page.restartBar.row);
            answer(page.restartAlert, 1);
            tryVerify(() => page.messageAlert.opened);
            compare(page.messageAlert.title, "Could not restart");
            answer(page.messageAlert, 1);
        }

        function test_stops_the_download() {
            mockPackageKit.addUpdate("chromium", "143", "web browser");
            startWithUpdates();
            compare(status(), "1 Update Available");
            mockPackageKit.hold("UpdatePackages");
            click("item-check");
            tryVerify(() => mockPackageKit.holding());
            mockPackageKit.step(8, 20, true, "chromium");
            const stop = find("item-check");
            tryVerify(() => stop.visible && stop.y > find("updateProgress").y);
            compare(stop.text, "Stop");
            click("item-check");
            tryCompare(find("updateStatus"), "text", "1 Update Available");
            verify(mockPackageKit.calls().includes("Cancel"));
            compare(find("item-check").text, "Update Now");
        }

        function test_asks_before_removing() {
            mockPackageKit.addUpdate("chromium", "143", "web browser");
            mockPackageKit.addConsequence("remove", "oldthing");
            mockPackageKit.addConsequence("remove", "libold1");
            const page = startWithUpdates();
            verify(find("removalList").visible);
            verify(find("removal-oldthing").visible);
            click("item-check");
            tryVerify(() => page.confirmAlert.opened);
            compare(page.confirmAlert.title, "Remove 2 packages?");
            compare(page.confirmAlert.message, "Installing the updates removes libold1 and oldthing.");
            answer(page.confirmAlert, 0);
            verify(!mockPackageKit.calls().some(call => call.startsWith("UpdatePackages")));
            tryCompare(find("item-check"), "activeFocus", true);
            click("item-check");
            answer(page.confirmAlert, 1);
            tryVerify(() => mockPackageKit.calls().some(call => call === "UpdatePackages chromium"));
            tryCompare(find("updateStatus"), "text", "1 Package Updated");
        }

        function test_names_in_a_sentence() {
            const page = start("software-update");
            compare(page.list(["a"]), "a");
            compare(page.list(["a", "b", "c"]), "a, b and c");
            compare(page.list(["a", "b", "c", "d", "e", "f"]), "a, b, c, d, e and f");
            compare(page.list(["a", "b", "c", "d", "e", "f", "g"]), "a, b, c, d, e and 2 more");
        }

        function test_shows_them_all() {
            for (let i = 10; i < 30; ++i)
                mockPackageKit.addUpdate("package" + i, "2", "");
            const page = startWithUpdates();
            compare(status(), "20 Updates Available");
            compare(findChild(view, "update-package18"), null);
            compare(find("update-package17").subtitle, "2");
            compare(find("showAllUpdates").text, "Show All 20");
            find("showAllUpdates").forceActiveFocus(Qt.TabFocusReason);
            keyClick(Qt.Key_Return);
            tryVerify(() => findChild(view, "update-package29") !== null);
            verify(!find("showAllUpdates").visible);
            tryVerify(() => page.flickable.contentHeight > page.flickable.height);
        }

        function test_problems_and_held_back() {
            mockPackageKit.fail("RefreshCache", 2, "Cannot refresh cache whilst offline");
            start("software-update");
            tryCompare(find("updateStatus"), "text", "Could Not Check for Updates");
            const card = find("updateStatus").parent.parent.parent;
            compare(card.footer, "This computer is not connected to the internet.");
            // Again, once it is.
            mockPackageKit.fail("RefreshCache", 0);
            mockPackageKit.addUpdate("held", "2", "", 9);
            click("item-check");
            tryCompare(find("updateStatus"), "text", "mFruit OS Is Up to Date");
            compare(card.footer, "1 more update waits for something that is not available yet.");
        }

        function test_without_packagekit() {
            mockPackageKit.stop();
            start("software-update");
            tryCompare(find("updateStatus"), "text", "Updates Are Not Available");
            verify(mockPackageKit.start());
            click("item-check");
            tryCompare(find("updateStatus"), "text", "mFruit OS Is Up to Date");
        }

        function test_goes_on_when_the_page_is_left() {
            root.width = 700; // one column
            mockPackageKit.addUpdate("chromium", "143", "web browser");
            startWithUpdates();
            mockPackageKit.hold("UpdatePackages");
            click("item-check");
            tryVerify(() => mockPackageKit.holding());
            keyClick(Qt.Key_Escape);
            tryCompare(view, "topPage", view.rootPage);
            tryCompare(view, "settled", true);
            compare(find("page-general").value, "Installing\u2026");
            mockPackageKit.step(9, 60, false, "chromium");
            view.navigator.openPath("software-update");
            tryCompare(view, "settled", true);
            compare(status(), "Installing\u2026");
            mockPackageKit.finish();
            tryCompare(find("updateStatus"), "text", "1 Package Updated");
        }

        // In the list it is beside General, and in there beside its own row.
        function test_count_in_the_list() {
            root.width = 700; // one column
            mockPackageKit.setFiles(false, 12);
            start("");
            compare(find("page-general").value, "12 Updates");
            view.navigator.open("general");
            tryCompare(view, "settled", true);
            compare(find("page-software-update").value, "12 Updates");
            compare(mockPackageKit.calls(), []);
        }

        function test_opened_at_its_setting() {
            const page = start("software-update/check");
            tryCompare(page, "highlightedItem", "check");
        }
    }
}
