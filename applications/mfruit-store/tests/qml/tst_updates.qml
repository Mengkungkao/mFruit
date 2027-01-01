// The Updates page of mFruit Store: the apps with a newer version and the other
// packages, updating one or all of them, and what it says about it.
import QtQuick
import QtTest
import MFruit
import MFruit.Store

Item {
    id: root

    width: 1280
    height: 900

    Component {
        id: storeView

        StoreView {
            anchors.fill: parent
            focus: true
        }
    }

    TestCase {
        name: "Updates"
        when: windowShown

        property StoreView view: null
        readonly property string vlc: "app-org.videolan.vlc"
        readonly property string thonny: "app-org.thonny.Thonny.desktop"

        function initTestCase() {
            if (mockPackages === null)
                skip("needs dbus-daemon");
        }

        function init() {
            root.width = 1280;
            root.height = 900;
            Theme.reduceMotion = true;
            mockPackages.reset();
            mockCore.reset();
            mockSystem.reset();
            testStore.setCatalogue(true, true);
            testStore.takePiAppsAway();
            testStore.takeMFruitAppsAway();
            testStore.setAsksForUpdates(false);
            testStore.forgetRestart();
            testStore.setLook(false, "orange");
            // Two apps, a kernel and a package that is up to date.
            for (const [name, here, there] of [["vlc", "2.0", "3.0"], ["thonny", "4.0", "5.0"],
                                               ["linux-image-rpi-v8", "6.1", "6.2"], ["bash", "5", "5"]]) {
                mockPackages.setInstalled(name, here);
                mockPackages.addPackage(name, there);
            }
        }

        function cleanup() {
            testStore.setAsksForUpdates(false);
        }

        function find(name) {
            const found = findChild(view, name);
            verify(found !== null, "no " + name);
            return found;
        }

        function button(name) {
            return findChild(find(name), "rowButton");
        }

        function title() {
            return find("updatesTitle").text;
        }

        function start() {
            view = createTemporaryObject(storeView, root, { store: testStore.make() });
            tryVerify(() => !view.store.loading);
            tryCompare(view, "settled", true);
            waitForRendering(view);
        }

        // The Updates page, once it knows.
        function open(expected) {
            start();
            mouseClick(find("nav-updates"));
            tryVerify(() => title() === expected, 5000, "the title");
            waitForRendering(view);
        }

        function addMany() {
            for (let i = 10; i < 30; ++i) {
                mockPackages.setInstalled("lib" + i, "1");
                mockPackages.addPackage("lib" + i, "2");
            }
        }

        function updateActions() {
            return mockPackages.actions().filter(call => call !== "RefreshCache");
        }

        function test_nothing_is_downloaded_before() {
            start();
            wait(50);
            compare(mockPackages.calls(), []);
            compare(view.store.updateCount, 0);
            verify(!findChild(find("nav-updates"), "badge").visible);
        }

        function test_lists_apps_and_the_rest() {
            mockPackages.setDownloadSize(84400000);
            mockPackages.addConsequence("UpdatePackages", "vlc", "install", "libnew1");
            open("3 Updates Available");
            compare(mockPackages.calls()[0], "RefreshCache");
            compare(find("updatesDetail").text, "84 MB to download \u00B7 1 new package");
            compare(view.listPage.list.count, 2);
            compare(find(vlc).command, "Update");
            compare(find(thonny).command, "Update");
            compare(view.store.otherUpdates.map(update => update.name), ["libnew1", "linux-image-rpi-v8"]);
            verify(find("update-linux-image-rpi-v8").subtitle.startsWith("6.2"));
            compare(find("update-linux-image-rpi-v8").value, "");
            compare(find("update-libnew1").value, "New");
            verify(findChild(view, "update-vlc") === null);
            compare(findChild(find("nav-updates"), "badge").visible, true);
            compare(find("nav-updates").badge, 3);
            verify(!find("removals").visible && !find("restartCard").visible && !find("message").visible);
            compare(updateActions(), []);
        }

        // mFruit apps come with the packages, and alone.
        function test_mfruit_apps() {
            testStore.addMFruitApps();
            testStore.setMFruitApp("org.mfruitos.Maker", "1.0", "1.1");
            testStore.releaseMFruitApps();
            open("4 Updates Available");
            compare(view.listPage.list.count, 3);
            mouseClick(find("updateAll"));
            tryCompare(view.store, "appUpdateCount", 0);
            verify(updateActions().length > 0);
        }

        function test_only_an_mfruit_app() {
            for (const name of ["vlc", "thonny", "linux-image-rpi-v8"])
                mockPackages.setInstalled(name, "");
            testStore.addMFruitApps();
            testStore.setMFruitApp("org.mfruitos.Maker", "1.0", "1.1");
            testStore.releaseMFruitApps();
            open("1 Update Available");
            compare(find("updateAll").text, "Update All");
            mouseClick(find("updateAll"));
            tryVerify(() => title() === "Everything Is Up to Date");
            compare(updateActions(), []);
        }

        // Known a moment after the start, without its page.
        function test_counts_before_it_is_opened() {
            testStore.setAsksForUpdates(true);
            start();
            tryCompare(find("nav-updates"), "badge", 3);
            compare(mockPackages.calls(), ["GetUpdates"]);
        }

        // PackageKit lists these too, where the archives would put an older
        // version in place of a newer one: nobody is to be told to update.
        function test_older_versions_are_no_updates() {
            mockPackages.addPackage("thonny", "4.0");
            mockPackages.addListed(20, "thonny", "3.0");
            mockPackages.addListed(13, "bash", "5");
            testStore.setAsksForUpdates(true);
            start();
            tryVerify(() => view.store.updateCount > 0);
            compare(mockPackages.calls(), ["GetUpdates"]);
            compare(view.store.updateCount, 2);
            compare(find("nav-updates").badge, 2);
            mouseClick(find("nav-installed"));
            waitForRendering(view);
            compare(find(vlc).command, "Update");
            verify(find(thonny).command !== "Update");
        }

        // How many there are is said once it has looked, with new lists.
        function test_says_how_many_after_the_check() {
            testStore.setAsksForUpdates(true);
            start();
            tryCompare(find("nav-updates"), "badge", 3);
            mockPackages.hold("RefreshCache");
            mouseClick(find("nav-updates"));
            tryVerify(() => mockPackages.holding());
            waitForRendering(view);
            compare(title(), "Checking for Updates\u2026");
            compare(find("updatesDetail").text, "");
            mockPackages.finish();
            tryVerify(() => title() === "3 Updates Available", 5000, "the title");
        }

        function test_updates_all() {
            open("3 Updates Available");
            mockPackages.hold("UpdatePackages");
            mouseClick(find("updateAll"));
            tryVerify(() => mockPackages.holding());
            compare(updateActions(), ["UpdatePackages linux-image-rpi-v8 thonny vlc 6.2"]);
            verify(view.store.busy);
            mockPackages.step(8, 40, true, "vlc");
            tryCompare(find("updatesDetail"), "text", "40% \u00B7 vlc");
            compare(title(), "Downloading\u2026");
            verify(find("updatesProgress").visible);
            // Each app says so too, and cannot be updated once more.
            verify(find(vlc).busy && find(thonny).busy && !button(vlc).enabled);
            view.store.get("org.videolan.vlc");
            compare(updateActions().length, 1);
            compare(find("updateAll").text, "Stop");
            verify(find("updateAll").enabled);
            mockPackages.step(9, 70, false, "vlc");
            tryVerify(() => title() === "Installing\u2026");
            verify(!find("updateAll").enabled);
            mockPackages.finish();
            tryVerify(() => title() === "3 Packages Updated");
            tryCompare(view.listPage.list, "count", 0);
            compare(view.store.otherUpdates.length, 0);
            compare(mockPackages.installed("vlc"), "3.0");
            compare(find("nav-updates").badge, 0);
            verify(!view.store.busy);
            // The kernel is in use once the computer restarts.
            verify(find("restartCard").visible);
            verify(!find("message").visible);
        }

        function test_stops() {
            open("3 Updates Available");
            mockPackages.hold("UpdatePackages");
            mouseClick(find("updateAll"));
            tryVerify(() => mockPackages.holding());
            mockPackages.step(8, 20, true, "vlc");
            tryVerify(() => find("updateAll").enabled && find("updateAll").text === "Stop");
            mouseClick(find("updateAll"));
            tryVerify(() => title() === "3 Updates Available");
            tryCompare(find(vlc), "busy", false);
            compare(find(vlc).command, "Update");
            compare(find("updatesNote").text, "");
            compare(mockPackages.installed("vlc"), "2.0");
        }

        // One by itself; the others are still there for Update All.
        function test_updates_one() {
            open("3 Updates Available");
            mouseClick(button(vlc));
            tryCompare(view.listPage.list, "count", 1);
            tryVerify(() => title() === "2 Updates Available");
            compare(updateActions(), ["UpdatePackages vlc 3.0"]);
            tryCompare(view.store, "canUpdateAll", true);
            mouseClick(find("updateAll"));
            tryVerify(() => title() === "2 Packages Updated");
            compare(updateActions()[1], "UpdatePackages linux-image-rpi-v8 thonny 6.2");
        }

        // While one is, all cannot be.
        function test_all_waits_for_one() {
            open("3 Updates Available");
            mockPackages.hold("UpdatePackages");
            mouseClick(button(vlc));
            tryVerify(() => mockPackages.holding());
            verify(!find("updateAll").enabled);
            verify(!find(thonny).busy);
            mockPackages.finish();
            tryVerify(() => title() === "2 Updates Available" && find("updateAll").enabled);
        }

        // Nothing goes without a question.
        function test_something_would_go() {
            mockPackages.setInstalled("mpv", "1");
            mockPackages.addConsequence("UpdatePackages", "vlc", "remove", "mpv");
            open("3 Updates Available");
            verify(find("removals").visible);
            verify(find("removal-mpv").visible);
            mouseClick(find("updateAll"));
            tryCompare(find("updateAlert"), "opened", true);
            verify(find("updateAlert").message.includes("mpv"));
            keyClick(Qt.Key_Escape);
            tryCompare(find("updateAlert"), "opened", false);
            compare(updateActions(), []);
            mouseClick(find("updateAll"));
            tryCompare(find("updateAlert"), "opened", true);
            keyClick(Qt.Key_Return);
            tryVerify(() => title() === "3 Packages Updated");
            compare(mockPackages.installed("mpv"), "");
        }

        function test_up_to_date() {
            for (const name of ["vlc", "thonny", "linux-image-rpi-v8"])
                mockPackages.setInstalled(name, "");
            open("Everything Is Up to Date");
            compare(view.listPage.list.count, 0);
            verify(!find("otherUpdates").visible && !find("message").visible);
            compare(find("updateAll").text, "Check Again");
            mockPackages.addPackage("bash", "6", true);
            mouseClick(find("updateAll"));
            tryVerify(() => title() === "1 Update Available");
            compare(mockPackages.calls().filter(call => call === "RefreshCache").length, 2);
        }

        function test_offline() {
            mockPackages.fail("RefreshCache", 2, "Cannot refresh cache whilst offline");
            // What the lists that are here say is still shown.
            open("3 Updates Available");
            verify(find("updatesNote").text.includes("not connected"));
        }

        function test_says_what_went_wrong() {
            open("3 Updates Available");
            mockPackages.fail("UpdatePackages", 46, "no room");
            mouseClick(find("updateAll"));
            tryVerify(() => find("updatesNote").text !== "" && title() === "3 Updates Available");
            tryCompare(find(vlc), "busy", false);
            compare(mockPackages.installed("vlc"), "2.0");
        }

        function test_many() {
            addMany();
            root.height = 500;
            open("23 Updates Available");
            const all = find("showAllUpdates");
            compare(all.text, "Show All 21");
            verify(findChild(view, "update-lib29") === null);
            // The keyboard brings it into view.
            all.forceActiveFocus();
            waitForRendering(view);
            const y = all.mapToItem(view, 0, 0).y;
            verify(y >= 0 && y + all.height <= view.height, y);
            keyClick(Qt.Key_Return);
            tryVerify(() => findChild(view, "update-lib29") !== null);
            verify(!all.visible);
        }

        function test_restarts() {
            open("3 Updates Available");
            mouseClick(find("updateAll"));
            tryVerify(() => find("restartCard").visible);
            waitForRendering(view);
            mouseClick(find("restart"));
            tryCompare(find("restartAlert"), "opened", true);
            keyClick(Qt.Key_Escape);
            tryCompare(find("restartAlert"), "opened", false);
            compare(mockSystem.restarts(), 0);
            mockSystem.reset(true);
            mouseClick(find("restart"));
            tryCompare(find("restartAlert"), "opened", true);
            keyClick(Qt.Key_Return);
            tryVerify(() => mockSystem.restarts() === 1);
            tryCompare(find("listAlert"), "opened", true);
            compare(find("listAlert").title, "Not Restarted");
        }

        function test_with_the_keyboard() {
            open("3 Updates Available");
            view.listPage.searchField.forceActiveFocus();
            keyClick(Qt.Key_Down);
            verify(find("updateAll").activeFocus);
            verify(find("updateAll").visualFocus);
            keyClick(Qt.Key_Down);
            verify(view.listPage.list.activeFocus);
            compare(view.listPage.list.currentIndex, 0);
            keyClick(Qt.Key_Up);
            verify(find("updateAll").activeFocus);
            keyClick(Qt.Key_Up);
            verify(view.listPage.searchField.activeFocus);
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Right);
            keyClick(Qt.Key_Space);
            tryVerify(() => mockPackages.installed("vlc") === "3.0");
            keyClick(Qt.Key_2, Qt.ControlModifier);
            compare(view.place, "categories");
            keyClick(Qt.Key_3, Qt.ControlModifier);
            compare(view.place, "updates");
            keyClick(Qt.Key_4, Qt.ControlModifier);
            compare(view.place, "installed");
        }

        function test_search_goes_over_it() {
            open("3 Updates Available");
            view.listPage.searchText = "audacity";
            tryCompare(view.store.apps, "count", 1);
            tryVerify(() => findChild(view, "updatesTitle") === null);
            view.listPage.searchText = "";
            tryVerify(() => findChild(view, "updatesTitle") !== null);
            compare(view.listPage.list.count, 2);
            compare(title(), "3 Updates Available");
        }

        function test_an_app_from_it() {
            open("3 Updates Available");
            mouseClick(find(vlc), 60, 20);
            tryVerify(() => view.appPage !== null);
            compare(view.title, "VLC");
            compare(view.appPage.backTitle, "Updates");
        }

        function test_pi_apps_has_none() {
            testStore.addPiApps();
            open("3 Updates Available");
            verify(!find("updatesFootnote").text.includes("Pi-Apps"));
        }

        // What it says while it installs comes in above the apps: in a window
        // that shows only some of them, it is seen too.
        function test_stays_at_its_top() {
            root.width = 360;
            root.height = 500;
            open("3 Updates Available");
            const list = view.listPage.list;
            const atTop = () => find("updatesTitle").mapToItem(list, 0, 0).y >= 0;
            verify(atTop());
            mockPackages.hold("UpdatePackages");
            mouseClick(find("updateAll"));
            tryVerify(() => mockPackages.holding());
            mockPackages.step(8, 40, true, "vlc");
            tryVerify(() => find("updatesNote").visible);
            waitForRendering(view);
            tryVerify(atTop, 1000, "while it installs");
            mockPackages.finish();
            tryVerify(() => find("restartCard").visible);
            waitForRendering(view);
            tryVerify(atTop, 1000, "with a restart");
        }

        // The wheel scrolls it, and it stays where it was scrolled to.
        function test_scrolls() {
            root.height = 500;
            addMany();
            open("23 Updates Available");
            const list = view.listPage.list;
            // The first only tells Qt when the next one comes.
            for (let i = 0; i < 2; ++i) {
                mouseWheel(list, list.width / 2, list.height / 2, 0, -240);
                wait(20);
            }
            tryVerify(() => list.contentY > list.originY + 20);
            tryCompare(list, "moving", false);
            const there = list.contentY;
            wait(100);
            compare(list.contentY, there);
        }

        // Its top is seen, whatever comes in above the apps.
        function test_starts_at_its_top_data() {
            return [{ tag: "360", width: 360 }, { tag: "760", width: 760 }, { tag: "1280", width: 1280 }];
        }
        function test_starts_at_its_top(data) {
            root.width = data.width;
            addMany();
            open("23 Updates Available");
            const list = view.listPage.list;
            tryVerify(() => Math.abs(list.contentY - list.originY) < 1);
            for (const name of ["updatesTitle", "updateAll"]) {
                const item = find(name);
                const place = item.mapToItem(view, 0, 0, item.width, item.height);
                verify(place.x >= 0 && place.x + place.width <= view.width, name);
                verify(place.y >= list.mapToItem(view, 0, 0).y, name);
            }
            verify(find("updatesTitle").width >= 120);
            verify(!find("updatesTitle").truncated && !find("updatesDetail").truncated);
            // The words and the button are beside each other.
            const words = find("updatesTitle"), all = find("updateAll");
            verify(words.mapToItem(view, words.width, 0).x <= all.mapToItem(view, 0, 0).x);
        }
    }
}
