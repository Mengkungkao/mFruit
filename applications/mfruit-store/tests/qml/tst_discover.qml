// The Discover page: the cards and the rows of apps, what their buttons do,
// the keyboard, and the search over it.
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
        name: "Discover"
        when: windowShown

        property StoreView view: null
        readonly property DiscoverPage page: view !== null ? view.discoverPage : null

        function initTestCase() {
            if (mockPackages === null)
                skip("needs dbus-daemon");
        }

        function init() {
            Theme.reduceMotion = true;
            mockPackages.reset();
            mockCore.reset();
            testStore.setCatalogue(true, true);
            testStore.setDiscover(true);
            testStore.takePiAppsAway();
            testStore.takeMFruitAppsAway();
            testStore.setAsksForUpdates(false);
            testStore.setLook(false, "orange");
            mockPackages.addPackage("vlc", "3.0");
        }

        function cleanup() {
            testStore.setDiscover(false);
        }

        function find(name, inside = view) {
            const found = findChild(inside, name);
            verify(found !== null, "no " + name);
            return found;
        }

        function section(index) {
            return find("section-" + index);
        }

        // An app's row in a section.
        function app(index, id) {
            return find("app-" + id, section(index));
        }

        function start(width = 1280, word = "") {
            view = createTemporaryObject(storeView, root,
                                         { width: width, store: testStore.make(), startWord: word });
            tryVerify(() => !view.store.loading);
            tryCompare(view, "settled", true);
            waitForRendering(view);
        }

        // Where the keyboard is: the section, -1 for the cards, and the app.
        function at() {
            return page.activeFocus ? page.row + " " + page.at : "elsewhere";
        }

        function test_fits_data() {
            return [
                { tag: "360", width: 360, cards: 2, cardColumns: 1, apps: 3, columns: 1 },
                { tag: "700", width: 700, cards: 2, cardColumns: 2, apps: 4, columns: 2 },
                { tag: "1280", width: 1280, cards: 2, cardColumns: 2, apps: 6, columns: 3 },
                { tag: "1920", width: 1920, cards: 3, cardColumns: 3, apps: 8, columns: 4 }
            ];
        }

        function test_fits(data) {
            start(data.width);
            verify(view.showsDiscover);
            verify(find("nav-discover").current);
            compare(find("listTitle").text, "Discover");
            // The search field is there at every width.
            verify(find("searchField").visible);
            const inside = item => {
                const place = item.mapToItem(view, 0, 0, item.width, item.height);
                verify(place.x >= 0 && place.x + place.width <= view.width, item);
                return place;
            };
            const cards = [0, 1, 2].map(i => find("card-" + i)).filter(card => card.visible);
            compare(cards.length, data.cards);
            compare(cards.map(inside).filter(place => place.y === inside(cards[0]).y).length, data.cardColumns);
            for (const card of cards) {
                verify(find("cardText", card).truncated === false);
                verify(find("cardName", card).truncated === false);
            }
            const music = section(0);
            const rows = ["org.videolan.vlc", "org.audacityteam.Audacity", "org.example.Music", "org.example.MusicBox",
                          "org.example.OldMusic", "org.example.Amusical", "org.example.Zither", "org.pyzo.pyzo",
                          "org.spyder_ide.spyder"].map(id => app(0, id)).filter(row => row.visible);
            compare(rows.length, data.apps);
            compare(rows.map(inside).filter(place => place.y === inside(rows[0]).y).length, data.columns);
            // The next one is below it, and made once it is near.
            const below = music.y + music.height;
            page.positionViewAtIndex(1, ListView.End);
            verify(section(1).y >= below);
            page.positionViewAtBeginning();
            // The cards and See All end where the apps do.
            const right = inside(page).x + page.width - Theme.space.xs;
            const last = inside(cards[data.cardColumns - 1]);
            fuzzyCompare(last.x + last.width, right, 1);
            const all = find("seeAll", section(0));
            fuzzyCompare(inside(all).x + all.width - all.rightPadding, right, 1);
        }

        // At its top it stays there when the cards go under each other.
        function test_stays_at_its_top() {
            start(1280);
            for (const width of [400, 1920, 700, 360]) {
                view.width = width;
                waitForRendering(view, 200);
                tryVerify(() => page.atYBeginning, 1000, "at " + width);
                verify(!find("separator").visible);
                const card = find("card-0");
                verify(card.mapToItem(page, 0, 0).y >= 0, "at " + width);
            }
            // Scrolled, it is not taken back.
            mouseWheel(page, 100, 200, 0, -240);
            mouseWheel(page, 100, 200, 0, -240);
            tryVerify(() => !page.atYBeginning && !page.moving);
            const there = page.contentY;
            wait(50);
            compare(page.contentY, there);
        }

        // White on each colour, 4.5 to 1 as WCAG AA has it for small text.
        function test_can_be_read_data() {
            return [{ tag: "light", dark: false }, { tag: "dark", dark: true }];
        }

        function test_can_be_read(data) {
            testStore.setLook(data.dark, "orange");
            start();
            compare(Theme.dark, data.dark);
            const linear = c => c <= 0.03928 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4);
            for (const name in page.hues) {
                const card = find("card-0");
                card.hue = page.hues[name];
                const top = card.background.gradient.stops[0].color;
                const light = 0.2126 * linear(top.r) + 0.7152 * linear(top.g) + 0.0722 * linear(top.b);
                verify(1.05 / (light + 0.05) >= 4.5, name + " " + top + " " + 1.05 / (light + 0.05));
            }
        }

        function test_opens_a_card() {
            start();
            compare(find("cardName", find("card-0")).text, "Thonny");
            mouseClick(find("card-0"));
            tryVerify(() => view.appPage !== null);
            compare(view.title, "Thonny");
            compare(view.appPage.backTitle, "Discover");
            keyClick(Qt.Key_Escape);
            tryCompare(view, "settled", true);
            verify(view.showsDiscover);
            compare(at(), "-1 0");
        }

        function test_gets_and_opens() {
            start();
            const vlc = app(0, "org.videolan.vlc");
            compare(vlc.command, "Get");
            mouseClick(find("rowButton", vlc));
            tryCompare(vlc, "command", "Open");
            compare(mockPackages.installed("vlc"), "3.0");
            compare(view.appPage, null);
            mouseClick(find("rowButton", vlc));
            tryVerify(() => mockCore.launched().length === 1);
            compare(mockCore.launched()[0], "vlc.desktop");
            // Beside its button it opens the page.
            mouseClick(vlc, 40, 40);
            tryVerify(() => view.appPage !== null);
            compare(view.title, "VLC");
        }

        function test_see_all() {
            start();
            // Nothing is in this one's category.
            verify(!find("seeAll", section(2)).visible);
            mouseClick(find("seeAll", section(1)));
            compare(find("listTitle").text, "Coding");
            compare(view.store.apps.count, 2);
            verify(!view.showsDiscover);
            verify(find("nav-discover").current);
            compare(find("listBack").text, "Discover");
            mouseClick(find("listBack"));
            verify(view.showsDiscover);
            compare(view.store.apps.filter, "");
        }

        function test_search_goes_over_it() {
            start();
            const before = page;
            keyClick(Qt.Key_P);
            keyClick(Qt.Key_Y);
            verify(!view.showsDiscover);
            tryCompare(view.store.apps, "count", 3);
            verify(findChild(view.listPage.list, "app-org.pyzo.pyzo") !== null);
            keyClick(Qt.Key_Escape);
            verify(view.showsDiscover);
            compare(page, before);
            verify(view.listPage.searchField.activeFocus);
        }

        function test_with_the_keyboard() {
            start(1920);
            // Nothing that is typed in has the keyboard yet.
            verify(view.listPage.activeFocus);
            verify(!view.listPage.searchField.activeFocus);
            keyClick(Qt.Key_Down);
            compare(at(), "-1 0");
            keyClick(Qt.Key_Left);
            compare(at(), "-1 0");
            keyClick(Qt.Key_Right);
            keyClick(Qt.Key_Right);
            keyClick(Qt.Key_Right);
            compare(at(), "-1 2");
            // The third of three is over the fourth of four.
            keyClick(Qt.Key_Down);
            compare(at(), "0 3");
            verify(app(0, "org.example.MusicBox").current);
            keyClick(Qt.Key_Down);
            compare(at(), "0 7");
            keyClick(Qt.Key_Right);
            compare(at(), "0 7");
            keyClick(Qt.Key_Down);
            compare(at(), "1 1");
            keyClick(Qt.Key_Down);
            compare(at(), "2 0");
            keyClick(Qt.Key_Down);
            compare(at(), "2 0");
            keyClick(Qt.Key_Up);
            keyClick(Qt.Key_Up);
            compare(at(), "0 4");
            keyClick(Qt.Key_Up);
            keyClick(Qt.Key_Up);
            compare(at(), "-1 0");
            keyClick(Qt.Key_Up);
            verify(view.listPage.searchField.activeFocus);
            // Space is the button, Return the page, and back is where it was.
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Down);
            compare(at(), "0 0");
            keyClick(Qt.Key_Space);
            tryVerify(() => mockPackages.installed("vlc") === "3.0");
            keyClick(Qt.Key_Return);
            tryVerify(() => view.appPage !== null);
            compare(view.title, "VLC");
            keyClick(Qt.Key_Escape);
            tryCompare(view, "settled", true);
            compare(at(), "0 0");
            // See All is a stop of Tab.
            find("seeAll", section(1)).forceActiveFocus(Qt.TabFocusReason);
            keyClick(Qt.Key_Return);
            compare(view.category, "coding");
            keyClick(Qt.Key_Escape);
            verify(view.showsDiscover);
        }

        // What the keyboard is on is on the screen, all of it.
        function test_scrolls_with_the_keyboard() {
            start(700);
            view.height = 420;
            waitForRendering(view);
            verify(page.atYBeginning);
            keyClick(Qt.Key_Down);
            for (const [key, name] of [[Qt.Key_Down, "app-org.videolan.vlc"], [Qt.Key_Down, "app-org.example.Music"],
                                       [Qt.Key_Down, "app-org.thonny.Thonny.desktop"],
                                       [Qt.Key_Down, "app-org.example.Zither"], [Qt.Key_Up, ""], [Qt.Key_Up, ""],
                                       [Qt.Key_Up, ""], [Qt.Key_Up, "card-0"]]) {
                keyClick(key);
                waitForRendering(view, 200);
                const item = name === "" ? null : name.startsWith("card") ? find(name) : app(page.row, name.slice(4));
                if (item === null)
                    continue;
                const place = item.mapToItem(page, 0, 0, item.width, item.height);
                verify(place.y >= 0 && place.y + place.height <= page.height, name + " " + place);
            }
            verify(page.atYBeginning);
            compare(find("separator").visible, false);
            mouseWheel(page, 200, 200, 0, -240);
            mouseWheel(page, 200, 200, 0, -240);
            tryVerify(() => !page.atYBeginning);
            verify(find("separator").visible);
            // Chosen again, it starts at its top.
            mouseClick(find("nav-discover"));
            verify(page.atYBeginning);
        }

        // Asked for an app, it does not make the page under it first.
        function test_starts_with_an_app() {
            start(1280, "vlc");
            tryVerify(() => view.appPage !== null);
            compare(view.discoverPage, null);
            keyClick(Qt.Key_Escape);
            tryCompare(view, "settled", true);
            verify(view.showsDiscover);
            verify(page !== null);
        }

        // One click of the wheel: a row of apps and a half, not less than one.
        function test_a_click_of_the_wheel() {
            start();
            view.height = 400;
            // The first only tells Qt when the next one comes.
            mouseWheel(page, 200, 200, 0, -120);
            wait(20);
            tryCompare(page, "moving", false);
            const before = page.contentY;
            mouseWheel(page, 200, 200, 0, -120);
            tryVerify(() => page.contentY > before);
            tryCompare(page, "moving", false);
            fuzzyCompare(page.contentY - before, 120, 6);
        }

        // mFruit Store's own icon, before the title of its first page.
        function test_has_the_logo() {
            start();
            const logo = find("listLogo"), title = find("listTitle");
            verify(logo.visible);
            tryVerify(() => logo.showsPicture, 5000, "the picture");
            const place = logo.mapToItem(view, 0, 0, logo.width, logo.height);
            const words = title.mapToItem(view, 0, 0, title.width, title.height);
            verify(place.x + place.width < words.x);
            fuzzyCompare(place.y + place.height / 2, words.y + words.height / 2, 1);
            // The other places have only their name, where it always was.
            mouseClick(find("nav-installed"));
            verify(!logo.visible);
            verify(title.mapToItem(view, 0, 0).x < words.x);
            compare(title.x, view.margin);
            mouseClick(find("nav-discover"));
            verify(logo.visible);
            find("searchField").text = "vlc";
            compare(title.text, "Search");
            verify(!logo.visible);
        }

        function test_no_catalogue() {
            mockPackages.fail("RefreshCache", 5, "no network");
            testStore.setCatalogue(false, false);
            start();
            verify(!view.showsDiscover);
            verify(find("message").visible);
            compare(find("messageTitle").text, "No Apps to Show");
            compare(find("listTitle").text, "Discover");
        }

        // Without a list of apps to show, all of them are.
        function test_no_list() {
            testStore.setDiscover(false);
            start();
            verify(!view.showsDiscover);
            compare(find("listTitle").text, "All Apps");
            compare(view.listPage.list.count, 11);
        }

        function test_all_apps_are_a_category() {
            start();
            keyClick(Qt.Key_2, Qt.ControlModifier);
            compare(view.place, "categories");
            compare(view.categoriesPage.grid.count, 4);
            mouseClick(find("category-all"));
            compare(find("listTitle").text, "All Apps");
            compare(view.store.apps.count, 11);
            compare(find("listBack").text, "Categories");
            keyClick(Qt.Key_1, Qt.ControlModifier);
            verify(view.showsDiscover);
        }
    }
}
