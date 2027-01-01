// The buttons in mFruit Store's lists: getting, opening, updating and stopping
// an app without its page, and what is said when that does not work.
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
        name: "Buttons"
        when: windowShown

        property StoreView view: null
        readonly property string vlc: "app-org.videolan.vlc"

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
            testStore.takeMFruitAppsAway();
            testStore.setAsksForUpdates(false);
            testStore.setLook(false, "orange");
            mockPackages.addPackage("vlc", "3.0");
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

        function start() {
            view = createTemporaryObject(storeView, root, { store: testStore.make() });
            tryVerify(() => !view.store.loading);
            tryCompare(view, "settled", true);
            waitForRendering(view);
        }

        function count(item, kind) {
            let n = item instanceof kind ? 1 : 0;
            for (const child of item.children)
                n += count(child, kind);
            return n;
        }

        // Lists make many rows at once: the spinner is there when it spins.
        function test_makes_what_it_shows() {
            start();
            compare(count(find(vlc), ActivityIndicator), 0);
            mockPackages.hold("InstallPackages");
            mouseClick(button(vlc));
            tryVerify(() => count(find(vlc), ActivityIndicator) === 1);
            verify(count(find(vlc), Item) > 10);
        }

        function test_gets_and_opens() {
            start();
            // Showing the list asks PackageKit nothing.
            compare(mockPackages.calls(), []);
            compare(button(vlc).text, "Get");
            verify(button(vlc).height >= Theme.space.touchTarget);
            mockPackages.hold("InstallPackages");
            mouseClick(button(vlc));
            compare(view.appPage, null);
            tryVerify(() => mockPackages.holding());
            verify(find(vlc).busy);
            mockPackages.step(8, 40, true, "vlc");
            tryCompare(find(vlc), "progress", 0.4);
            verify(button(vlc).enabled);
            mockPackages.step(9, 70, false, "vlc");
            tryCompare(find(vlc), "progress", 0.7);
            verify(!button(vlc).enabled);
            mockPackages.finish();
            tryCompare(find(vlc), "busy", false);
            tryCompare(find(vlc), "command", "Open");
            compare(mockPackages.actions(), ["InstallPackages vlc 3.0"]);
            mouseClick(button(vlc));
            tryVerify(() => mockCore.launched().length === 1);
            compare(mockCore.launched()[0], "vlc.desktop");
            verify(!find("listAlert").opened);
        }

        function test_stops() {
            start();
            mockPackages.hold("InstallPackages");
            mouseClick(button(vlc));
            tryVerify(() => mockPackages.holding());
            mockPackages.step(8, 40, true, "vlc");
            tryCompare(find(vlc), "cancellable", true);
            mouseClick(button(vlc));
            tryCompare(find(vlc), "busy", false);
            compare(find(vlc).command, "Get");
            compare(mockPackages.installed("vlc"), "");
            verify(!find("listAlert").opened);
        }

        function test_updates() {
            testStore.setAsksForUpdates(true);
            mockPackages.setInstalled("vlc", "2.0");
            mockPackages.setInstalled("thonny", "4");
            start();
            tryCompare(find(vlc), "command", "Update");
            compare(find("app-org.thonny.Thonny.desktop").command, "Open");
            mouseClick(button(vlc));
            tryCompare(find(vlc), "command", "Open");
            compare(mockPackages.installed("vlc"), "3.0");
            compare(mockPackages.actions(), ["UpdatePackages vlc 3.0"]);
        }

        // Nothing goes without a question: that is on the app's page.
        function test_something_else_would_go() {
            mockPackages.addConsequence("InstallPackages", "vlc", "remove", "mpv");
            mockPackages.setInstalled("mpv", "1");
            start();
            for (let again = 0; again < 2; ++again) {
                mouseClick(button(vlc));
                tryCompare(find("listAlert"), "opened", true);
                compare(find("listAlert").title, "VLC");
                verify(find("listAlert").message.includes("mpv"));
                compare(mockPackages.actions(), []);
                if (again === 0) {
                    keyClick(Qt.Key_Escape);
                    tryCompare(find("listAlert"), "opened", false);
                }
            }
            keyClick(Qt.Key_Return);
            tryVerify(() => view.appPage !== null);
            compare(view.title, "VLC");
            compare(mockPackages.actions(), []);
        }

        function test_says_what_went_wrong() {
            mockPackages.fail("InstallPackages", 46, "no room");
            start();
            mouseClick(button(vlc));
            tryCompare(find("listAlert"), "opened", true);
            compare(find("listAlert").title, "VLC");
            verify(find("listAlert").message !== "");
            compare(find(vlc).command, "Get");
        }

        function test_an_app_of_pi_apps_opens_its_page() {
            testStore.addPiApps();
            start();
            tryCompare(view.store.apps, "total", 16);
            view.listPage.searchText = "obsidian";
            tryVerify(() => findChild(view, "app-pi-apps:Obsidian") !== null);
            waitForRendering(view);
            compare(button("app-pi-apps:Obsidian").text, "Get");
            mouseClick(button("app-pi-apps:Obsidian"));
            tryVerify(() => view.appPage !== null);
            verify(find("piAppsWarning").visible);
            verify(!view.store.busy);
        }

        function test_with_the_keyboard() {
            start();
            view.listPage.searchText = "vlc";
            tryCompare(view.store.apps, "count", 1);
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Space);
            tryCompare(find(vlc), "command", "Open");
            compare(view.appPage, null);
        }

        function test_installed_with_nothing_to_open() {
            mockPackages.setInstalled("example-zither", "1");
            start();
            view.listPage.searchText = "zither";
            tryVerify(() => findChild(view, "app-org.example.Zither") !== null);
            tryCompare(find("app-org.example.Zither"), "note", "Installed");
            verify(!button("app-org.example.Zither").visible);
        }
    }
}
