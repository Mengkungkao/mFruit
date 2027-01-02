// The list of apps with the keyboard and the mouse: what is installed, what
// search finds, opening pages, and what it says without a catalogue.
import QtQuick
import QtTest
import MFruit
import MFruit.Store

Item {
    id: root

    width: 760
    height: 900

    Component {
        id: storeView

        StoreView {
            anchors.fill: parent
            focus: true
        }
    }

    TestCase {
        name: "List"
        when: windowShown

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
            testStore.takeMFruitAppsAway();
            testStore.setLook(false, "orange");
        }

        function test_pi_apps_are_named() {
            testStore.addPiApps();
            view = createTemporaryObject(storeView, root, { store: testStore.make() });
            tryCompare(view.store.apps, "total", 16);
            view.listPage.searchText = "obsidian";
            tryCompare(view.store.apps, "count", 1);
            tryVerify(() => findChild(view, "app-pi-apps:Obsidian") !== null);
            compare(findChild(view, "app-pi-apps:Obsidian").note, "Pi-Apps");
        }

        function find(name) {
            const found = findChild(view, name);
            verify(found !== null, "no " + name);
            return found;
        }

        function open(word = "") {
            view = createTemporaryObject(storeView, root, { store: testStore.make(), startWord: word });
            verify(view !== null);
            return view;
        }

        function start(word = "") {
            open(word);
            tryVerify(() => !view.store.loading);
            tryCompare(view, "settled", true);
            waitForRendering(view);
            return view;
        }

        function names() {
            const apps = view.store.apps;
            const list = [];
            for (let i = 0; i < apps.count; ++i)
                list.push(apps.app(apps.idAt(i)).name);
            return list;
        }

        function test_installed_ones() {
            mockPackages.setInstalled("vlc", "1:3.0.24-1");
            mockPackages.setInstalled("bash", "5");
            start();
            tryCompare(view.listPage.list, "count", 11);
            compare(names()[0], "Amusical");
            verify(!find("message").visible);
            tryCompare(find("app-org.videolan.vlc"), "command", "Open");
            compare(find("app-org.example.Amusical").command, "Get");
            view.goTo("installed");
            tryVerify(() => names().length === 1 && names()[0] === "VLC");
            tryVerify(() => findChild(view, "app-org.videolan.vlc") !== null);
            verify(find("app-org.videolan.vlc").iconSource.toString().endsWith("vlc_vlc.png"));
            // Nothing was missing: PackageKit was not asked.
            compare(mockPackages.calls(), []);
        }

        // No text field has the keyboard when the Store opens, nor back on the
        // list from an app: on a touch screen that alone would bring up the
        // on-screen keyboard.
        function test_opens_without_a_text_field() {
            start();
            verify(view.listPage.activeFocus);
            verify(!view.listPage.searchField.activeFocus);
            // Down goes to the first app all the same.
            keyClick(Qt.Key_Down);
            verify(view.listPage.list.activeFocus);
            compare(view.listPage.list.currentIndex, 0);
            // A shortcut, or a key that does something, is no search.
            view.listPage.reset();
            view.listPage.restoreFocus();
            keyClick(Qt.Key_X, Qt.ControlModifier);
            keyClick(Qt.Key_Backspace);
            keyClick(Qt.Key_Space);
            verify(!view.listPage.searchField.activeFocus);
            compare(view.listPage.searchText, "");
            view.openWord("vlc");
            tryVerify(() => view.appPage !== null);
            keyClick(Qt.Key_Escape);
            tryCompare(view, "settled", true);
            verify(view.listPage.activeFocus);
            verify(!view.listPage.searchField.activeFocus);
        }

        // From a row too, and Escape clears it with the keyboard on neither.
        function test_typing_searches() {
            start();
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_P);
            verify(view.listPage.searchField.activeFocus);
            keyClick(Qt.Key_Y);
            compare(view.listPage.searchText, "py");
            tryCompare(view.listPage.list, "count", 3);
            view.listPage.restoreFocus();
            view.listPage.rest.forceActiveFocus();
            keyClick(Qt.Key_Escape);
            compare(view.listPage.searchText, "");
        }

        function test_search_with_the_keyboard() {
            start();
            for (const key of [Qt.Key_P, Qt.Key_Y])
                keyClick(key);
            tryCompare(view.listPage.list, "count", 3);
            compare(names(), ["Pyzo", "Spyder", "Thonny"]);
            // Down goes into the list, and Up comes back out of it.
            keyClick(Qt.Key_Down);
            verify(view.listPage.list.activeFocus);
            compare(view.listPage.list.currentIndex, 0);
            verify(find("app-org.pyzo.pyzo").current);
            compare(view.columns, 2);
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Up);
            keyClick(Qt.Key_Up);
            verify(view.listPage.searchField.activeFocus);
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Right);
            keyClick(Qt.Key_Right);
            keyClick(Qt.Key_Return);
            tryVerify(() => view.appPage !== null);
            compare(view.title, "Thonny");
            // Escape leaves the page, to where the list was.
            keyClick(Qt.Key_Escape);
            compare(view.appPage, null);
            tryCompare(view, "settled", true);
            compare(view.title, "mFruit Store");
            verify(view.listPage.list.activeFocus);
            compare(view.listPage.list.currentIndex, 2);
            // Ctrl+F, and Escape clears the field.
            keyClick(Qt.Key_F, Qt.ControlModifier);
            verify(view.listPage.searchField.activeFocus);
            keyClick(Qt.Key_Escape);
            compare(view.listPage.searchText, "");
            tryCompare(view.listPage.list, "count", 11);
        }

        // The rows a list has, on the screen and for a screen reader.
        function rows(item) {
            if (!item.visible)
                return [];
            if (item instanceof AppRow)
                return [item];
            let all = [];
            for (const child of item.children)
                all = all.concat(rows(child));
            return all;
        }

        // Typing changes the rows that are there: none is made anew, and
        // those that are not needed are put away.
        function test_typing_keeps_the_rows() {
            start();
            const before = rows(view.listPage.list);
            compare(before.length, 11);
            for (const key of [Qt.Key_P, Qt.Key_Y])
                keyClick(key);
            tryCompare(view.listPage.list, "count", 3);
            const found = rows(view.listPage.list);
            compare(found.map(row => row.text).sort(), ["Pyzo", "Spyder", "Thonny"]);
            verify(found.every(row => before.includes(row)));
            verify(findChild(view, "app-org.videolan.vlc") === null);
            keyClick(Qt.Key_Escape);
            tryCompare(view.listPage.list, "count", 11);
            tryVerify(() => rows(view.listPage.list).length === 11);
            const after = rows(view.listPage.list);
            compare(after.map(row => row.text).sort(), names().sort());
            verify(after.every(row => before.includes(row)));
        }

        function test_enter_opens_the_first() {
            start();
            keyClick(Qt.Key_Return);
            compare(view.appPage, null);
            view.listPage.searchText = "music";
            keyClick(Qt.Key_Return);
            tryVerify(() => view.appPage !== null);
            compare(view.title, "Music");
        }

        function test_nothing_found() {
            start();
            view.listPage.searchText = "spreadsheet";
            tryCompare(find("message"), "visible", true);
            compare(find("messageTitle").text, "No Results for \u201Cspreadsheet\u201D");
            verify(!find("tryAgain").visible);
            // There is nothing to go down to.
            view.listPage.searchField.forceActiveFocus();
            keyClick(Qt.Key_Down);
            verify(view.listPage.searchField.activeFocus);
        }

        function test_installed_while_searching() {
            mockPackages.setInstalled("thonny", "4");
            start();
            view.listPage.searchText = "thonny";
            tryVerify(() => findChild(view, "app-org.thonny.Thonny.desktop") !== null);
            tryCompare(find("app-org.thonny.Thonny.desktop"), "command", "Open");
        }

        function test_mouse() {
            start();
            const row = find("app-org.audacityteam.Audacity");
            mouseClick(row, 100, row.height / 2);
            tryVerify(() => view.appPage !== null);
            compare(view.title, "Audacity");
            tryCompare(view, "settled", true);
            mouseClick(find("backButton"));
            compare(view.appPage, null);
            tryCompare(view, "settled", true);
        }

        function test_back_at_once_data() {
            return [{ tag: "slides", reduce: false }, { tag: "fades", reduce: true }];
        }

        // Before the page has moved at all, as on a computer that is busy: it
        // does not stay on top of the list, unseen.
        function test_back_at_once(data) {
            Theme.reduceMotion = data.reduce;
            start();
            view.openApp("org.videolan.vlc");
            view.back();
            compare(view.appPage, null);
            tryCompare(view, "settled", true);
            compare(view.listPage.above, null);
            compare(view.listPage.x, 0);
            // At once: a tap that waited its turn goes to the list, though the
            // page is deleted only a moment later.
            const row = find("app-org.example.Amusical");
            mouseClick(row, 100, row.height / 2);
            tryVerify(() => view.appPage !== null);
            compare(view.title, "Amusical");
        }

        function test_slides() {
            Theme.reduceMotion = false;
            start();
            view.openApp("org.videolan.vlc");
            verify(view.appPage.slide > 0);
            verify(!view.settled);
            tryCompare(view, "settled", true);
            view.back();
            verify(!view.settled);
            tryCompare(view, "settled", true);
        }

        function test_words_from_the_command_line() {
            start("vlc");
            tryVerify(() => view.appPage !== null);
            compare(view.title, "VLC");
            // Started again, for another app, and for a word that is none.
            view.openWord("org.thonny.Thonny");
            compare(view.title, "Thonny");
            tryCompare(view, "settled", true);
            view.openWord("strings");
            tryCompare(view, "settled", true);
            compare(view.appPage, null);
            compare(names(), ["Zither"]);
            verify(view.listPage.searchField.activeFocus);
            view.openWord("");
            compare(names(), ["Zither"]);
        }

        function test_gets_the_list_when_there_is_none() {
            testStore.setCatalogue(false, false);
            mockPackages.hold("RefreshCache");
            open("vlc");
            tryCompare(find("message"), "visible", true);
            compare(find("messageTitle").text, "Getting the List of Apps\u2026");
            tryVerify(() => mockPackages.holding());
            // Behind another installation.
            mockPackages.step(1, 101, true);
            tryCompare(find("messageTitle"), "text", "Waiting for another update to finish");
            testStore.setCatalogue(true, true);
            mockPackages.finish();
            tryVerify(() => !view.store.loading);
            // What was asked for opens now.
            tryVerify(() => view.appPage !== null);
            compare(view.title, "VLC");
            compare(mockPackages.calls().filter(c => c === "RefreshCache").length, 1);
        }

        function test_no_internet() {
            testStore.setCatalogue(false, false);
            mockPackages.fail("RefreshCache", 2, "no network");
            start();
            tryCompare(find("messageTitle"), "text", "No Apps to Show");
            compare(find("messageText").text, "This computer is not connected to the internet.");
            // Asked once, not over and over.
            wait(100);
            compare(mockPackages.calls(), ["RefreshCache"]);
            mockPackages.fail("RefreshCache", 0);
            testStore.setCatalogue(true, true);
            mouseClick(find("tryAgain"));
            tryCompare(view.listPage.list, "count", 11);
            verify(!find("message").visible);
        }

        function test_archives_without_a_list() {
            testStore.setCatalogue(false, false);
            start();
            tryCompare(find("messageTitle"), "text", "No Apps to Show");
            verify(find("messageText").text.includes("have no list of apps"));
        }

        function test_gets_the_icons() {
            testStore.setCatalogue(true, false);
            mockPackages.hold("RefreshCache");
            start();
            // The apps are there already.
            tryCompare(view.listPage.list, "count", 11);
            verify(!find("message").visible);
            tryVerify(() => mockPackages.holding());
            testStore.setCatalogue(true, true);
            mockPackages.finish();
            tryVerify(() => find("app-org.videolan.vlc").iconSource.toString() !== "");
            compare(mockPackages.calls(), ["RefreshCache"]);
        }

        function test_looks_as_the_desktop() {
            testStore.setLook(true, "purple");
            start();
            verify(Theme.dark);
            compare(Theme.accent, "purple");
            testStore.setLook(false, "blue");
            tryVerify(() => !Theme.dark);
            compare(Theme.accent, "blue");
        }
    }
}
