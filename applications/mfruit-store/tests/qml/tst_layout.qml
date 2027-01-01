// mFruit Store's window at every width: where the places to go to are, how many
// columns there are, and that what is open and typed stays when it changes.
import QtQuick
import QtTest
import MFruit
import MFruit.Store

Item {
    id: root

    width: 1920
    height: 900

    Component {
        id: storeView

        StoreView {
            focus: true
            height: 800
        }
    }

    TestCase {
        name: "Layout"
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

        function find(name) {
            const found = findChild(view, name);
            verify(found !== null, "no " + name);
            return found;
        }

        function start(width) {
            view = createTemporaryObject(storeView, root, { width: width, store: testStore.make() });
            tryVerify(() => !view.store.loading);
            tryCompare(view, "settled", true);
            waitForRendering(view);
        }

        function place(item) {
            return item.mapToItem(view, 0, 0, item.width, item.height);
        }

        function test_fits_data() {
            return [
                { tag: "360", width: 360, layout: "narrow", columns: 1 },
                { tag: "599", width: 599, layout: "narrow", columns: 1 },
                { tag: "600", width: 600, layout: "medium", columns: 2 },
                { tag: "899", width: 899, layout: "medium", columns: 2 },
                { tag: "900", width: 900, layout: "wide", columns: 2 },
                { tag: "1280", width: 1280, layout: "wide", columns: 3 },
                { tag: "1920", width: 1920, layout: "wide", columns: 4 }
            ];
        }

        function test_fits(data) {
            start(data.width);
            compare(view.layout, data.layout);
            compare(view.columns, data.columns);
            // Everything is inside the window, and nothing on top of another.
            const parts = ["nav-discover", "nav-categories", "nav-updates", "nav-installed", "searchField",
                           "appList"].map(
                name => place(find(name)));
            for (const part of parts) {
                verify(part.x >= 0 && part.y >= 0, part);
                verify(part.x + part.width <= view.width && part.y + part.height <= view.height, part);
                verify(part.width >= 44 && part.height >= 36, part);
            }
            for (let i = 0; i < parts.length; ++i) {
                for (let j = i + 1; j < parts.length; ++j) {
                    const a = parts[i], b = parts[j];
                    verify(a.x + a.width <= b.x || b.x + b.width <= a.x || a.y + a.height <= b.y
                           || b.y + b.height <= a.y, i + " and " + j);
                }
            }
            // As many beside each other as there are columns.
            const tops = [0, 1, 2, 3].map(i => place(find("app-" + view.store.apps.idAt(i))).y);
            compare(tops.filter(y => y === tops[0]).length, data.columns);
        }

        function test_the_size_changes() {
            start(1280);
            for (const key of [Qt.Key_P, Qt.Key_Y])
                keyClick(key);
            tryCompare(view.store.apps, "count", 3);
            // The field moves with its text and the keyboard.
            for (const width of [700, 400, 1000]) {
                view.width = width;
                verify(view.listPage.searchField.activeFocus);
                compare(view.listPage.searchText, "py");
            }
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Return);
            tryVerify(() => view.appPage !== null);
            const page = view.appPage;
            view.width = 400;
            compare(view.appPage, page);
            verify(page.activeFocus);
            compare(page.width, 400);
            compare(view.layout, "narrow");
        }

        function test_categories_data() {
            return [{ tag: "narrow", width: 400 }, { tag: "wide", width: 1280 }];
        }

        function test_categories(data) {
            start(data.width);
            mouseClick(find("nav-categories"));
            verify(view.categoriesPage.visible);
            verify(!view.listPage.visible);
            compare(view.categoriesPage.grid.count, 4);
            mouseClick(find("category-coding"));
            compare(view.category, "coding");
            verify(view.listPage.visible);
            compare(find("listTitle").text, "Coding");
            compare(view.store.apps.count, 2);
            // An app from there goes back there, and that to the categories.
            keyClick(Qt.Key_Return);
            tryVerify(() => view.appPage !== null);
            compare(view.title, "Pyzo");
            compare(view.appPage.backTitle, "Coding");
            keyClick(Qt.Key_Escape);
            tryCompare(view, "settled", true);
            compare(view.category, "coding");
            keyClick(Qt.Key_Escape);
            verify(view.categoriesPage.visible);
            // With the keyboard, from where it was, and back with the button.
            keyClick(Qt.Key_Right);
            keyClick(Qt.Key_Return);
            compare(view.category, "education");
            tryVerify(() => find("listBack").width > 44);
            mouseClick(find("listBack"));
            verify(view.categoriesPage.visible);
        }

        function test_by_mfruit_comes_first() {
            testStore.addMFruitApps();
            start(1280);
            tryCompare(view.store.apps, "total", 13);
            mouseClick(find("nav-categories"));
            compare(view.categories[1].id, "mfruit");
            mouseClick(find("category-mfruit"));
            compare(find("listTitle").text, "By mFruit");
            compare(view.store.apps.count, 1);
            keyClick(Qt.Key_Return);
            tryVerify(() => view.appPage !== null);
            compare(view.title, "Maker");
            compare(view.appPage.backTitle, "By mFruit");
        }

        function test_search_from_anywhere() {
            start(1280);
            view.goTo("categories");
            // The sidebar's field is there on every page.
            mouseClick(view.listPage.searchField);
            keyClick(Qt.Key_V);
            verify(view.listPage.visible);
            compare(find("listTitle").text, "Search");
            keyClick(Qt.Key_L);
            keyClick(Qt.Key_Return);
            tryVerify(() => view.appPage !== null);
            compare(view.title, "VLC");
            tryCompare(view, "settled", true);
            // Typing on leaves the app's page.
            mouseClick(view.listPage.searchField);
            keyClick(Qt.Key_C);
            compare(view.appPage, null);
            verify(view.listPage.searchField.activeFocus);
            keyClick(Qt.Key_Escape);
            verify(view.categoriesPage.visible);
            compare(view.store.apps.filter, "");
        }

        function test_places() {
            mockPackages.setInstalled("thonny", "4");
            start(1280);
            verify(find("nav-discover").current);
            view.openApp("org.videolan.vlc");
            mouseClick(find("nav-installed"));
            compare(view.appPage, null);
            verify(find("nav-installed").current);
            tryCompare(view.store.apps, "count", 1);
            mockPackages.setInstalled("thonny", "");
            keyClick(Qt.Key_1, Qt.ControlModifier);
            compare(view.place, "discover");
            compare(view.store.apps.count, 11);
            keyClick(Qt.Key_2, Qt.ControlModifier);
            compare(view.place, "categories");
        }

        function test_nothing_installed() {
            start(1280);
            view.goTo("installed");
            compare(find("messageTitle").text, "No Apps Here Yet");
            verify(find("message").visible);
        }
    }
}
