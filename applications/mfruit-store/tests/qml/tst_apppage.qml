// An app's page with the keyboard and the mouse, against a stand-in for
// PackageKit: installing, waiting, cancelling, opening, updating, removing,
// and what goes wrong.
import QtQuick
import QtTest
import MFruit
import MFruit.Store

Item {
    id: root

    width: 760
    height: 1000

    Component {
        id: storeView

        StoreView {
            anchors.fill: parent
            focus: true
        }
    }

    TestCase {
        name: "AppPage"
        when: windowShown

        readonly property string lockHeld:
            "E: Could not get lock /var/lib/dpkg/lock-frontend. It is held by process 9 (apt)\n"
        property StoreView view: null

        function initTestCase() {
            if (mockPackages === null)
                skip("needs dbus-daemon");
        }

        function init() {
            Theme.reduceMotion = true;
            mockPackages.reset();
            mockCore.reset();
            testStore.setCatalogue(true, true);
            testStore.takePiAppsAway();
            testStore.setLook(false, "orange");
            mockPackages.addPackage("vlc", "1:3.0.24-0+deb13u1");
        }

        function find(name) {
            const found = findChild(view, name);
            verify(found !== null, "no " + name);
            return found;
        }

        // The label in an item that shows this text.
        function labelOf(item, text) {
            if (item.text === text && item.truncated !== undefined)
                return item;
            for (const child of item.children) {
                const found = labelOf(child, text);
                if (found !== null)
                    return found;
            }
            return null;
        }

        function start(word = "vlc") {
            view = createTemporaryObject(storeView, root, { store: testStore.make(), startWord: word });
            verify(view !== null);
            tryVerify(() => view.appPage !== null);
            tryCompare(view, "settled", true);
            tryCompare(view.appPage.software, "looking", false);
            return view.appPage;
        }

        function click(name) {
            const item = find(name);
            tryCompare(item, "visible", true);
            waitForRendering(view, 200);
            mouseClick(item);
        }

        function test_what_it_says() {
            mockPackages.setDownloadSize(84000000);
            mockPackages.addConsequence("InstallPackages", "vlc", "install", "libvlc5");
            mockPackages.addConsequence("InstallPackages", "vlc", "install", "vlc-bin");
            start();
            compare(find("appName").text, "VLC");
            compare(find("developer").text, "VideoLAN et al.");
            verify(find("description").text.startsWith("VLC plays most multimedia files"));
            compare(find("getButton").text, "Install");
            verify(!find("openButton").visible);
            verify(!find("removeRow").visible);
            verify(!find("activity").visible);
            verify(!find("problem").visible);
            compare(find("versionRow").value, "3.0.24");
            compare(find("downloadRow").value, "84 MB");
            compare(find("extraRow").value, "2 packages");
            compare(find("packageRow").value, "vlc");
        }

        function test_an_app_of_pi_apps() {
            testStore.addPiApps();
            const page = start("pi-apps:Obsidian");
            compare(find("appName").text, "Obsidian");
            // Before Install, what its script may do.
            verify(find("piAppsWarning").visible);
            verify(find("piAppsWarning").text.includes("full control of this computer"));
            compare(find("originRow").value, "Pi-Apps");
            verify(!find("packageRow").visible);
            verify(!find("versionRow").visible);
            verify(!find("removeRow").visible);
            verify(!find("detailsRow").visible);
            click("getButton");
            tryCompare(find("activityRow"), "text", "Installing\u2026");
            tryCompare(find("detailsRow"), "visible", true);
            tryCompare(find("lastLine"), "text", "100%");
            verify(!find("cancelRow").visible);
            verify(!find("details").visible);
            click("detailsRow");
            tryCompare(find("details"), "visible", true);
            tryCompare(find("details"), "text", "Installing Obsidian\n100%");
            testStore.releasePiApps();
            tryCompare(find("openButton"), "visible", true);
            verify(!find("problem").visible);
            click("openButton");
            tryVerify(() => mockCore.launched().length === 1);
            compare(mockCore.launched()[0], "obsidian.desktop");
            click("removeRow");
            tryCompare(page.confirmAlert, "opened", true);
            page.confirmAlert.clicked(1);
            tryCompare(find("getButton"), "visible", true);
        }

        function test_an_app_of_pi_apps_that_fails() {
            testStore.addPiApps();
            start("pi-apps:Broken");
            click("getButton");
            tryCompare(find("problem"), "visible", true);
            verify(find("problemText").text.startsWith("Broken could not be installed."));
            verify(find("detailsRow").visible);
            click("detailsRow");
            verify(find("details").text.endsWith("E: it went wrong"));
        }

        function test_debians_apps_say_nothing_of_pi_apps() {
            start();
            verify(!find("piAppsWarning").visible);
            verify(!find("originRow").visible);
            verify(!find("detailsRow").visible);
        }

        function test_installs_and_opens() {
            const page = start();
            // The keyboard starts at the button.
            tryCompare(find("getButton"), "activeFocus", true);
            mockPackages.hold("InstallPackages");
            keyClick(Qt.Key_Return);
            tryCompare(find("activity"), "visible", true);
            compare(find("activityRow").text, "Preparing\u2026");
            verify(!find("getButton").visible);
            tryVerify(() => mockPackages.holding());
            mockPackages.step(8, 40, true, "vlc");
            tryCompare(find("activityRow"), "text", "Downloading\u2026");
            compare(find("activityRow").value, "40%");
            compare(find("progressRow").progress, 0.4);
            verify(find("cancelRow").visible);
            tryCompare(find("cancelRow"), "activeFocus", true);
            verify(view.store.busy);
            mockPackages.step(9, 70, false, "vlc");
            tryCompare(find("activityRow"), "text", "Installing\u2026");
            verify(!find("cancelRow").visible);
            mockPackages.finish();
            tryCompare(find("openButton"), "visible", true);
            verify(!find("getButton").visible);
            verify(!find("activity").visible);
            verify(!view.store.busy);
            tryCompare(find("removeRow"), "visible", true);
            // The keyboard went to the next button.
            tryCompare(find("openButton"), "activeFocus", true);
            keyClick(Qt.Key_Space);
            tryVerify(() => mockCore.launched().length === 1);
            compare(mockCore.launched()[0], "vlc.desktop");
            verify(!page.messageAlert.opened);
            // The list says so.
            keyClick(Qt.Key_Escape);
            view.goTo("installed");
            tryCompare(view.store.apps, "count", 1);
            compare(view.store.apps.idAt(0), "org.videolan.vlc");
        }

        function test_waits_for_another() {
            start();
            mockPackages.fail("InstallPackages", 26, lockHeld);
            click("getButton");
            tryCompare(find("activityRow"), "text", "Waiting for another update to finish");
            tryVerify(() => mockPackages.actions().length >= 3);
            compare(find("activityRow").text, "Waiting for another update to finish");
            compare(find("activityRow").value, "");
            verify(!find("progressRow").known);
            verify(!find("problem").visible);
            // By itself, once the other has finished.
            mockPackages.fail("InstallPackages", 0);
            tryCompare(find("openButton"), "visible", true);
        }

        function test_cancels_while_it_waits() {
            start();
            mockPackages.fail("InstallPackages", 26, lockHeld);
            click("getButton");
            tryCompare(find("activityRow"), "text", "Waiting for another update to finish");
            click("cancelRow");
            tryCompare(find("getButton"), "visible", true);
            verify(!find("problem").visible);
            mockPackages.fail("InstallPackages", 0);
            wait(150);
            compare(mockPackages.installed("vlc"), "");
        }

        function test_goes_on_when_the_page_is_left() {
            start();
            mockPackages.hold("InstallPackages");
            click("getButton");
            tryVerify(() => mockPackages.holding());
            keyClick(Qt.Key_Escape);
            compare(view.appPage, null);
            verify(view.store.busy);
            // Opened again, it shows how far it is. The page that was left may
            // still be there, on its way out.
            view.openWord("vlc");
            mockPackages.step(8, 40, true, "vlc");
            tryCompare(findChild(view.appPage, "activityRow"), "text", "Downloading\u2026");
            keyClick(Qt.Key_Escape);
            mockPackages.finish();
            tryVerify(() => !view.store.busy);
            compare(mockPackages.installed("vlc"), "1:3.0.24-0+deb13u1");
        }

        function test_updates() {
            mockPackages.setInstalled("vlc", "1:3.0.21-1");
            start();
            compare(find("getButton").text, "Update");
            verify(find("openButton").visible);
            compare(find("versionRow").value, "3.0.21");
            compare(find("newVersionRow").value, "3.0.24");
            click("getButton");
            tryCompare(find("versionRow"), "value", "3.0.24");
            tryCompare(find("newVersionRow"), "visible", false);
            verify(!find("getButton").visible);
            compare(mockPackages.actions(), ["UpdatePackages vlc 1:3.0.24-0+deb13u1"]);
        }

        function test_removes() {
            mockPackages.setInstalled("vlc", "1:3.0.24-0+deb13u1");
            mockPackages.setInstalled("vlc-l10n", "1");
            mockPackages.setInstalled("vlc-skins", "1");
            mockPackages.addConsequence("RemovePackages", "vlc", "remove", "vlc-skins");
            mockPackages.addConsequence("RemovePackages", "vlc", "remove", "vlc-l10n");
            const page = start();
            compare(find("removeRow").text, "Remove VLC");
            click("removeRow");
            tryCompare(page.confirmAlert, "opened", true);
            compare(page.confirmAlert.title, "Remove VLC?");
            compare(page.confirmAlert.message, "This also removes vlc-l10n and vlc-skins. The files you made stay.");
            // Enter does not remove; Escape puts the question away.
            keyClick(Qt.Key_Return);
            verify(page.confirmAlert.opened);
            keyClick(Qt.Key_Escape);
            tryCompare(page.confirmAlert, "opened", false);
            verify(view.appPage !== null);
            compare(mockPackages.actions(), []);
            click("removeRow");
            tryCompare(page.confirmAlert, "opened", true);
            page.confirmAlert.choose(1);
            tryCompare(find("getButton"), "text", "Install");
            tryCompare(find("getButton"), "visible", true);
            verify(!find("openButton").visible);
            verify(!find("removeRow").visible);
            compare(mockPackages.installed("vlc-l10n"), "");
        }

        // Installed in a terminal while the page is open: Remove names it.
        function test_names_what_came_since() {
            mockPackages.setInstalled("vlc", "1:3.0.24-0+deb13u1");
            const page = start();
            tryCompare(find("removeRow"), "visible", true);
            mockPackages.addConsequence("RemovePackages", "vlc", "remove", "vlc-plugin");
            mockPackages.setInstalled("vlc-plugin", "1");
            tryVerify(() => page.software.alsoRemoved.length === 1);
            click("removeRow");
            tryCompare(page.confirmAlert, "opened", true);
            compare(page.confirmAlert.message, "This also removes vlc-plugin. The files you made stay.");
            keyClick(Qt.Key_Escape);
        }

        // From Open, Tab goes down the page to Remove.
        function test_the_keyboard_reaches_remove() {
            mockPackages.setInstalled("vlc", "1:3.0.24-0+deb13u1");
            const page = start();
            tryCompare(find("openButton"), "activeFocus", true);
            for (const row of ["versionRow", "packageRow", "removeRow"]) {
                keyClick(Qt.Key_Tab);
                verify(find(row).activeFocus, row);
            }
            keyClick(Qt.Key_Return);
            tryCompare(page.confirmAlert, "opened", true);
            keyClick(Qt.Key_Escape);
        }

        // What happens to the app does not take the keyboard from a row.
        function test_the_keyboard_stays_on_a_row() {
            start();
            mockPackages.hold("InstallPackages");
            click("getButton");
            tryVerify(() => mockPackages.holding());
            mockPackages.step(8, 40, true, "vlc");
            tryCompare(find("cancelRow"), "activeFocus", true);
            keyClick(Qt.Key_Tab);
            tryCompare(find("versionRow"), "activeFocus", true);
            mockPackages.step(8, 41, true, "vlc");
            tryCompare(find("activityRow"), "value", "41%");
            wait(50);
            verify(find("versionRow").activeFocus);
            mockPackages.finish();
            tryCompare(find("openButton"), "visible", true);
            tryCompare(view.appPage.software, "looking", false);
            wait(50);
            verify(find("versionRow").activeFocus);
        }

        // One that goes away does leave it to the first button.
        function test_a_row_that_goes_leaves_the_keyboard() {
            mockPackages.setInstalled("vlc", "1:3.0.21-1");
            const page = start();
            tryCompare(find("newVersionRow"), "visible", true);
            find("newVersionRow").forceActiveFocus();
            verify(find("newVersionRow").activeFocus);
            page.software.update();
            tryCompare(find("versionRow"), "value", "3.0.24");
            tryCompare(find("newVersionRow"), "visible", false);
            tryCompare(find("openButton"), "activeFocus", true);
        }

        function test_comes_with_mfruit_os() {
            mockPackages.setInstalled("vlc", "1:3.0.24-0+deb13u1");
            mockPackages.setInstalled("mfruitos-desktop", "0.9");
            mockPackages.addConsequence("RemovePackages", "vlc", "remove", "mfruitos-desktop");
            start();
            tryCompare(find("requiredRow"), "visible", true);
            compare(find("requiredRow").text, "Comes with mFruit OS");
            verify(!find("removeRow").visible);
            verify(find("openButton").visible);
        }

        function test_asks_before_something_goes() {
            mockPackages.setInstalled("old-player", "1");
            mockPackages.addConsequence("InstallPackages", "vlc", "remove", "old-player");
            const page = start();
            click("getButton");
            tryCompare(page.confirmAlert, "opened", true);
            compare(page.confirmAlert.title, "Install VLC?");
            compare(page.confirmAlert.message, "This removes old-player.");
            verify(!page.software.busy);
            keyClick(Qt.Key_Return);
            tryCompare(find("openButton"), "visible", true);
            compare(mockPackages.installed("old-player"), "");
        }

        function test_says_what_went_wrong() {
            start();
            mockPackages.fail("InstallPackages", 46, "");
            click("getButton");
            tryCompare(find("problem"), "visible", true);
            compare(find("problemText").text, "There is not enough free space for VLC.");
            verify(find("getButton").visible);
            // Gone once it is tried again.
            mockPackages.fail("InstallPackages", 0);
            click("getButton");
            tryCompare(find("openButton"), "visible", true);
            verify(!find("problem").visible);
        }

        function test_not_available() {
            start("thonny");
            verify(find("unavailable").visible);
            verify(!find("getButton").visible);
            verify(!find("versionRow").visible);
        }

        function test_not_opened() {
            mockPackages.setInstalled("vlc", "1:3.0.24-0+deb13u1");
            mockCore.reset(true);
            const page = start();
            click("openButton");
            tryCompare(page.messageAlert, "opened", true);
            compare(page.messageAlert.message, "VLC could not be opened.");
            keyClick(Qt.Key_Return);
            tryCompare(page.messageAlert, "opened", false);
        }

        // An app that nothing starts, such as one for the terminal.
        function test_nothing_to_open() {
            mockPackages.addPackage("example-zither", "1.0-1");
            mockPackages.setInstalled("example-zither", "1.0-1");
            start("example-zither");
            verify(!find("openButton").visible);
            tryCompare(find("removeRow"), "visible", true);
        }

        // apt in a terminal, while the page is open.
        function test_changed_elsewhere() {
            start();
            verify(find("getButton").visible);
            mockPackages.setInstalled("vlc", "1:3.0.24-0+deb13u1");
            tryCompare(find("openButton"), "visible", true);
            tryCompare(find("removeRow"), "visible", true);
            mockPackages.setInstalled("vlc", "");
            tryCompare(find("getButton"), "visible", true);
            verify(!find("openButton").visible);
        }

        function test_narrow() {
            root.width = 360;
            start();
            const button = find("getButton");
            const right = button.mapToItem(view, button.width, 0).x;
            verify(right <= 360, "the button ends at " + right);
            // What it waits for is said in full.
            mockPackages.fail("InstallPackages", 26, lockHeld);
            click("getButton");
            tryCompare(find("activityRow"), "text", "Waiting for another update to finish");
            const label = labelOf(find("activityRow"), find("activityRow").text);
            verify(label !== null);
            verify(!label.truncated, "cut off at " + label.width);
            root.width = 760;
        }
    }
}
