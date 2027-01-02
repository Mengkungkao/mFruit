// The home screen with the mouse: where the icons are, a tap, swipes and
// the wheel, arranging by press and hold, folders made, opened, renamed and
// emptied, and the Search pill. tst_qml.cpp gives it eight apps; the screen
// is small enough for six a page (40-pixel icons, three columns and two
// rows). Reduce Motion is on, so nothing glides.
import QtQuick
import QtTest
import MFruit
import MFruit.Shell
import "../.."
import "../../sizes.js" as Sizes

// TestCase draws nothing (it is not visible): the item under test is beside it.
Item {
    id: root

    // Whether the home screen was loaded as soon as it was made.
    property bool loadedAtFirst: true

    width: 340
    height: 400

    HomeScreen {
        id: home

        anchors.fill: parent
        topInset: 32
        bottomInset: 80
        onDroppedOnDock: desktopId => DockApps.pin(desktopId)
        Component.onCompleted: root.loadedAtFirst = loaded
    }

    Component {
        id: folderIcon

        FolderIcon {
        }
    }

    TestCase {
        name: "HomeScreen"
        when: windowShown

        SignalSpy {
            id: launched

            target: home
            signalName: "launched"
        }

        SignalSpy {
            id: searchAsked

            target: home
            signalName: "searchRequested"
        }

        SignalSpy {
            id: menuAsked

            target: home
            signalName: "menuRequested"
        }

        function initTestCase() {
            Theme.reduceMotion = true;
            HomeLayout.reset();
            wait(700); // until moves animate
        }

        function cell(id) {
            const found = findChild(home, "cell app:" + id + ".desktop");
            verify(found, id);
            return found;
        }

        // The middle of an icon, in the home screen's coordinates.
        function middle(item) {
            return item.mapToItem(home, item.width / 2, Theme.space.xxs + home.iconSize / 2);
        }

        function drag(from, to) {
            mousePress(home, from.x, from.y);
            wait(600); // press and hold
            mouseMove(home, (from.x + to.x) / 2, (from.y + to.y) / 2, -1, Qt.LeftButton);
            mouseMove(home, to.x, to.y, -1, Qt.LeftButton);
        }

        // An app's icon is as big here as in the dock: one rule for both.
        function test_0_icons_as_big_as_in_the_dock() {
            compare(home.iconSize, Sizes.appIcon(home.width, home.height));
            compare(home.iconSize, 40);
            compare(Sizes.appIcon(1920, 1080), 56);
            compare(Sizes.appIcon(1080, 1920), 56);
            compare(Sizes.appIcon(1280, 720), 40);
            compare(Sizes.appIcon(3840, 2160), 72);
        }

        // Another size, and back: the pages are as they were.
        function test_0_another_size() {
            const before = HomeLayout.describe();
            home.iconScale = 0.8;
            compare(home.iconSize, 32);
            compare(home.columns, 3); // the names keep their room
            home.iconScale = 1.25;
            compare(home.iconSize, 50);
            tryVerify(() => HomeLayout.capacity === home.columns * home.rows);
            home.iconScale = 1;
            tryCompare(HomeLayout, "capacity", 6);
            compare(HomeLayout.describe(), before);
        }

        function test_1_icons_fill_pages() {
            compare(home.columns, 3);
            compare(home.rows, 2);
            compare(HomeLayout.capacity, 6);
            compare(HomeLayout.pageCount, 2);
            compare(HomeLayout.describe(), "[Alder, Birch, Cedar, Elm, Fir, Hazel] [Maple, Oak]");
            compare(cell("alder").x, home.cellX(0, 0));
            compare(cell("alder").y, home.cellY(0));
            compare(cell("elm").y, home.cellY(3));
            compare(cell("maple").x, home.cellX(1, 0));
            verify(!HomeLayout.customised);
        }

        // Until its picture is there an icon shows a letter: the home screen
        // comes in once every icon has its own (Entrance).
        function test_1_loaded_once_the_icons_have_pictures() {
            verify(!root.loadedAtFirst);
            tryCompare(home, "loaded", true);
        }

        function test_1_a_folder_is_loaded_once_its_icons_are() {
            const folder = createTemporaryObject(folderIcon, home, {
                                                     apps: [{ name: "Alder", iconName: Apps.entry("alder.desktop").icon }]
                                                 });
            verify(!folder.loaded);
            tryCompare(folder, "loaded", true);
        }

        // The app icons that a folder of so many shows.
        function shownIn(folder) {
            const icons = [];
            for (let i = 0; i < 9; i++) {
                const icon = findChild(folder, "app " + i);
                if (icon)
                    icons.push(icon);
            }
            return icons;
        }

        function test_1_a_folders_apps_are_large_data() {
            return [
                { tag: "one", count: 1, shown: 1, size: 0.6 },
                { tag: "two", count: 2, shown: 2, size: 0.36 },
                { tag: "three", count: 3, shown: 3, size: 0.36 },
                { tag: "four", count: 4, shown: 4, size: 0.36 },
                { tag: "nine", count: 9, shown: 4, size: 0.36 }
            ];
        }

        // As few as four show, so that each can be made out, on the
        // smallest icon there is and on the biggest.
        function test_1_a_folders_apps_are_large(data) {
            for (const size of [40, 56, 72]) {
                const apps = [];
                for (let i = 0; i < data.count; i++)
                    apps.push({ name: "App " + i, iconName: "" });
                const folder = createTemporaryObject(folderIcon, home, { size: size, apps: apps });
                const icons = shownIn(folder);
                compare(icons.length, data.shown);
                let left = size, right = 0, top = size, bottom = 0;
                for (let i = 0; i < icons.length; i++) {
                    compare(icons[i].name, "App " + i);
                    verify(icons[i].size >= data.size * size, icons[i].size + " of " + size);
                    const at = icons[i].mapToItem(folder, 0, 0);
                    left = Math.min(left, at.x);
                    right = Math.max(right, at.x + icons[i].width);
                    top = Math.min(top, at.y);
                    bottom = Math.max(bottom, at.y + icons[i].height);
                }
                // In the middle, clear of the folder's edge.
                verify(left >= 0.07 * size && top >= 0.07 * size, left + "," + top + " of " + size);
                verify(Math.abs(left - (size - right)) <= 1, left + " " + right);
                verify(Math.abs(top - (size - bottom)) <= 1, top + " " + bottom);
            }
        }

        function test_2_tap_starts_the_app() {
            const at = middle(cell("birch"));
            mouseClick(home, at.x, at.y);
            compare(launched.count, 1);
            compare(launched.signalArguments[0][0], "birch.desktop");
            verify(!home.editing);
        }

        function test_3_swipe_and_wheel_turn_pages() {
            const y = home.cellY(3) + home.stepY - 6; // under the icons' names
            mouseDrag(home, 330, y, -220, 0);
            tryCompare(home, "currentPage", 1);
            mouseWheel(home, 200, y, 0, 120);
            compare(home.currentPage, 0);
            wait(300);
            mouseWheel(home, 200, y, 0, -120);
            compare(home.currentPage, 1);
            wait(300);
            mouseWheel(home, 200, y, 0, -120); // no page after the last
            compare(home.currentPage, 1);
            wait(300);
            mouseWheel(home, 200, y, 0, 120);
            compare(home.currentPage, 0);
        }

        function test_4_press_and_hold_arranges() {
            const from = middle(cell("alder"));
            // The left of Cedar's cell: its slot, not a folder with it.
            const to = Qt.point(home.gridLeft + 2 * home.stepX + 12, from.y);
            drag(from, to);
            verify(home.editing);
            verify(home.dragItem);
            wait(300);
            compare(HomeLayout.describe(), "[Birch, Cedar, Alder, Elm, Fir, Hazel] [Maple, Oak]");
            mouseRelease(home, to.x, to.y);
            verify(!home.dragItem);
            verify(HomeLayout.customised);
            tryCompare(cell("alder"), "x", home.cellX(0, 2));
            compare(cell("birch").x, home.cellX(0, 0));
            verify(home.editing);
        }

        function test_5_drop_on_an_app_makes_a_folder() {
            const from = middle(cell("birch"));
            const onto = middle(cell("cedar"));
            drag(from, Qt.point(onto.x - 4, onto.y + 2));
            wait(600);
            compare(home.folderTarget, "app:cedar.desktop");
            mouseRelease(home, onto.x - 4, onto.y + 2);
            compare(HomeLayout.describe(), "[Graphics{Cedar, Birch}, Alder, Elm, Fir, Hazel] [Maple, Oak]");
            verify(HomeLayout.isFolder(HomeLayout.keyAt(0, 0)));
        }

        function test_6_done_and_a_folder_opens() {
            const done = findChild(home, "done");
            verify(done.visible);
            mouseClick(done);
            verify(!home.editing);
            const folder = findChild(home, "cell " + HomeLayout.keyAt(0, 0));
            const at = middle(folder);
            mouseClick(home, at.x, at.y);
            compare(home.openFolder, HomeLayout.keyAt(0, 0));
            const app = findChild(home, "folder app cedar.desktop");
            verify(app);
            // Bigger than on the page: there is room.
            const icon = findChild(app, "icon");
            verify(icon.size >= 1.2 * home.iconSize, icon.size);
            verify(icon.y + icon.height <= app.height, icon.height + " in " + app.height);
            mouseClick(app, app.width / 2, Theme.space.xxs + home.iconSize / 2);
            compare(launched.signalArguments[launched.count - 1][0], "cedar.desktop");
            compare(home.openFolder, "");
        }

        function test_7_rename_a_folder() {
            home.editing = true;
            const folder = findChild(home, "cell " + HomeLayout.keyAt(0, 0));
            const at = middle(folder);
            mouseClick(home, at.x, at.y); // folders open while arranging too
            compare(home.openFolder, HomeLayout.keyAt(0, 0));
            const title = findChild(home, "folderName");
            compare(title.text, "Graphics");
            verify(!title.readOnly);
            mouseClick(title);
            title.selectAll();
            keyClick(Qt.Key_P);
            keyClick(Qt.Key_I);
            keyClick(Qt.Key_X);
            keyClick(Qt.Key_Return);
            compare(HomeLayout.describe(), "[pix{Cedar, Birch}, Alder, Elm, Fir, Hazel] [Maple, Oak]");
        }

        function test_8_drag_out_of_a_folder() {
            verify(home.openFolder !== "");
            const app = findChild(home, "folder app birch.desktop");
            const from = app.mapToItem(home, app.width / 2, Theme.space.xxs + home.iconSize / 2);
            drag(from, Qt.point(from.x, 8)); // above the card
            mouseRelease(home, from.x, 8);
            compare(home.openFolder, "");
            compare(HomeLayout.describe(), "[pix{Cedar}, Alder, Elm, Fir, Hazel, Birch] [Maple, Oak]");
            home.editing = false;
        }

        function test_9_search_pill() {
            const pill = findChild(home, "searchPill");
            tryCompare(pill, "dots", false); // a moment after arranging
            mouseClick(pill);
            compare(searchAsked.count, 1);
        }

        function test_a_right_click_asks_for_the_menu() {
            HomeLayout.reset();
            wait(0);
            launched.clear();
            const at = middle(cell("birch"));
            mouseClick(home, at.x, at.y, Qt.RightButton);
            compare(menuAsked.count, 1);
            compare(launched.count, 0);
            verify(!home.editing);
            compare(menuAsked.signalArguments[0][0], "birch.desktop");
            const icon = menuAsked.signalArguments[0][1];
            compare(icon.width, home.iconSize);
            verify(Math.abs(icon.x + icon.width / 2 - at.x) <= 1 && Math.abs(icon.y + icon.height / 2 - at.y) <= 1);
            // Held, it does not arrange.
            mousePress(home, at.x, at.y, Qt.RightButton);
            wait(600);
            verify(!home.editing);
            mouseRelease(home, at.x, at.y, Qt.RightButton);
        }

        // From the dock: the icons make room where it is, and it takes that
        // place; out of a folder too, if it was in one.
        function test_a_an_app_from_the_dock() {
            HomeLayout.reset();
            DockApps.pin("maple.desktop");
            home.editing = false;
            home.goTo(0, false);
            wait(0);
            compare(HomeLayout.describe().indexOf("Maple"), -1);
            // The icons may still be sliding to where the layout has them.
            for (const [slot, id] of [[0, "alder"], [1, "birch"], [2, "cedar"]]) {
                tryVerify(() => cell(id).x === home.cellX(0, slot) && cell(id).y === home.cellY(slot), 5000, id);
            }
            const birch = Qt.point(cell("birch").x, cell("birch").y), cedar = Qt.point(cell("cedar").x, cell("cedar").y);
            home.incomingPoint = middle(cell("birch"));
            home.incoming = true;
            compare(home.incomingSlot, 1);
            compare(cell("alder").x, home.cellX(0, 0));
            tryCompare(cell("birch"), "x", cedar.x);
            tryCompare(cell("birch"), "y", cedar.y);
            // The page's last one goes to the next page.
            tryCompare(cell(HomeLayout.keyAt(0, 5).slice(4, -8)), "x", home.cellX(1, 0));
            const at = home.receive("maple.desktop");
            verify(!home.incoming);
            compare(HomeLayout.keyAt(0, 1), "app:maple.desktop");
            compare(HomeLayout.keyAt(0, 2), "app:birch.desktop");
            compare(DockApps.pinned.indexOf("maple.desktop"), -1);
            compare(cell("maple").x, birch.x);
            const there = middle(cell("maple"));
            verify(Math.abs(there.x - at.x) <= 1 && Math.abs(there.y - at.y) <= 1, there + " " + at);

            const folder = HomeLayout.makeFolder("app:maple.desktop", "app:birch.desktop");
            HomeLayout.commit();
            DockApps.pin("maple.desktop");
            compare(HomeLayout.takeFromDock("maple.desktop", 0, 0), "app:maple.desktop");
            HomeLayout.commit();
            compare(HomeLayout.keyAt(0, 0), "app:maple.desktop");
            verify(HomeLayout.isFolder(folder));
            compare(HomeLayout.takeFromDock("none.desktop", 0, 0), "");
            HomeLayout.reset();
        }

        // The dock is over the home screen, so HomeDrag draws an app there,
        // and the home screen leaves it out; only once HomeDrag can, and not
        // a folder, which the dock does not take.
        function test_a_over_the_dock_it_is_drawn_in_front() {
            HomeLayout.reset();
            home.dockArea = Qt.rect(100, 340, 140, 50);
            home.goTo(0, false);
            home.editing = false;
            wait(0);
            const birch = cell("birch");
            tryVerify(() => birch.x === home.cellX(0, 1) && birch.y === home.cellY(1));
            const from = middle(birch);
            drag(from, Qt.point(170, 250));
            home.carriedDrawn = true;
            verify(!home.carriedInFront);
            compare(birch.opacity, 1);
            // The icon reaches the dock before the pointer does.
            mouseMove(home, 170, 325, -1, Qt.LeftButton);
            verify(!home.overDock);
            verify(home.carriedInFront);
            compare(birch.opacity, 0);
            compare(home.carriedAt, Qt.point(170 - birch.grab.x, 325 - birch.grab.y));
            home.carriedDrawn = false;
            compare(birch.opacity, 1);
            home.carriedDrawn = true;
            mouseMove(home, 170, 200, -1, Qt.LeftButton);
            verify(!home.carriedInFront);
            compare(birch.opacity, 1);
            mouseRelease(home, 170, 200);
            verify(!home.carriedInFront);

            const folder = HomeLayout.makeFolder("app:alder.desktop", "app:birch.desktop");
            HomeLayout.commit();
            const icon = findChild(home, "cell " + folder);
            tryVerify(() => icon.x === home.cellX(0, icon.slot) && icon.y === home.cellY(icon.slot));
            drag(middle(icon), Qt.point(170, 365));
            verify(icon.dragging);
            verify(!home.carriedInFront);
            compare(icon.opacity, 1);
            mouseRelease(home, 170, 365);
            home.carriedDrawn = false;
            home.editing = false;
            home.dockArea = Qt.rect(0, 0, 0, 0);
            HomeLayout.reset();
        }

        // Held at a side with an app from the dock: the next page comes, and a
        // new one past the last.
        function test_a_from_the_dock_to_another_page() {
            HomeLayout.reset();
            DockApps.pin("maple.desktop");
            home.editing = false;
            home.goTo(0, false);
            wait(0);
            home.incomingPoint = Qt.point(home.width / 2, 150);
            home.incoming = true;
            home.incomingPoint = Qt.point(home.width - 5, 150);
            tryVerify(() => home.currentPage >= 1);
            // Once more: there is a page past the last one meanwhile.
            tryCompare(home, "currentPage", HomeLayout.pageCount);
            home.incomingPoint = Qt.point(home.width / 2, 150);
            wait(700);
            compare(home.currentPage, HomeLayout.pageCount);
            compare(home.incomingSlot, 0);
            const pages = HomeLayout.pageCount;
            verify(home.receive("maple.desktop"));
            compare(HomeLayout.pageCount, pages + 1);
            compare(HomeLayout.keyAt(pages, 0), "app:maple.desktop");
            compare(home.currentPage, pages);
            // Back to the first, and not taken: no page is left over.
            home.goTo(0, false);
            home.incoming = true;
            home.incoming = false;
            wait(700);
            compare(home.currentPage, 0);
            HomeLayout.reset();
        }

        // From an open folder onto the dock. The icon shows beside the card too.
        // To the new page, and then not let go there: back onto the dock, or
        // off the screen. That page goes, and the last one shows.
        function test_a_from_the_dock_to_a_new_page_and_back() {
            HomeLayout.reset();
            home.editing = false;
            const last = HomeLayout.pageCount - 1;
            home.goTo(last, false);
            wait(0);
            home.incomingPoint = Qt.point(home.width - 5, 150);
            home.incoming = true;
            tryCompare(home, "currentPage", last + 1);
            home.incoming = false;
            tryCompare(home, "currentPage", last);
            const first = HomeLayout.keyAt(last, 0);
            const icon = findChild(home, "cell " + first);
            verify(icon, first);
            tryVerify(() => Math.abs(icon.mapToItem(home, 0, 0).x - home.cellX(0, 0)) < 1, 5000, "the page is out of sight");
            compare(HomeLayout.pageCount, last + 1);
            HomeLayout.reset();
            home.goTo(0, false);
        }

        function test_a_from_a_folder_onto_the_dock_data() {
            return [{ tag: "mouse", touch: false, width: 340, height: 400 },
                    { tag: "the folder's only app", touch: false, width: 340, height: 400, only: true },
                    { tag: "finger", touch: true, width: 340, height: 400 },
                    { tag: "finger, Whisplay upright", touch: true, width: 480, height: 640 },
                    { tag: "finger, Whisplay on its side", touch: true, width: 640, height: 480 }];
        }
        function test_a_from_a_folder_onto_the_dock(data) {
            root.width = data.width;
            root.height = data.height;
            HomeLayout.reset();
            home.dockArea = Qt.rect(home.width / 2 - 70, home.height - 60, 140, 50);
            const onDock = Qt.point(home.width / 2, home.height - 35);
            home.goTo(0, false);
            const folder = HomeLayout.makeFolder("app:alder.desktop", "app:birch.desktop");
            HomeLayout.commit();
            if (data.only)
                DockApps.pin("alder.desktop");
            home.editing = false;
            wait(0);
            // Both still, before the mouse goes there: the icon slides to its
            // slot, and the card grows as it opens.
            const icon = findChild(home, "cell " + folder);
            tryVerify(() => icon.x === home.cellX(0, 0) && icon.y === home.cellY(0));
            const at = middle(icon);
            mouseClick(home, at.x, at.y);
            tryCompare(findChild(home, "folder"), "opacity", 1);
            tryCompare(findChild(home, "folderCard"), "scale", 1);
            const birch = findChild(home, "folder app birch.desktop");
            const carried = findChild(home, "carried");
            verify(!carried.visible);
            const from = birch.mapToItem(home, birch.width / 2, 20);
            const finger = data.touch ? touchEvent(home) : null;
            if (finger) {
                finger.press(0, home, from.x, from.y).commit();
                wait(600);
                for (let i = 1; i <= 6; i++)
                    finger.move(0, home, from.x + (onDock.x - from.x) * i / 6, from.y + (onDock.y - from.y) * i / 6).commit();
            } else {
                drag(from, onDock);
            }
            verify(carried.visible);
            // The dock is not dimmed meanwhile.
            tryCompare(findChild(home, "scrim"), "opacity", 0);
            verify(Math.abs(carried.x + carried.width / 2 - onDock.x) <= 1, carried.x);
            verify(home.overDock);
            compare(home.dockKey, "birch.desktop");
            if (finger)
                finger.release(0, home, onDock.x, onDock.y).commit();
            else
                mouseRelease(home, onDock.x, onDock.y);
            verify(!home.overDock);
            verify(!carried.visible);
            compare(home.openFolder, "");
            verify(DockApps.pinned.indexOf("birch.desktop") >= 0);
            verify(HomeLayout.describe().indexOf("Birch") < 0, HomeLayout.describe());
            // Out of the dock, it is in the folder again.
            DockApps.unpin("birch.desktop");
            DockApps.unpin("alder.desktop");
            verify(/\{[^}]*Birch/.test(HomeLayout.describe()), HomeLayout.describe());
            tryCompare(home, "folderShown", false);
            home.editing = false;
            home.dockArea = Qt.rect(0, 0, 0, 0);
            HomeLayout.reset();
            root.width = 340;
            root.height = 400;
        }

        // Something takes the mouse away in the middle of it: the app stays
        // in the folder, which stays open, over the dimmed screen.
        function test_a_from_a_folder_cut_short() {
            HomeLayout.reset();
            home.goTo(0, false);
            const folder = HomeLayout.makeFolder("app:alder.desktop", "app:birch.desktop");
            HomeLayout.commit();
            home.editing = false;
            wait(0);
            const icon = findChild(home, "cell " + folder);
            tryVerify(() => icon.x === home.cellX(0, 0) && icon.y === home.cellY(0));
            const at = middle(icon);
            mouseClick(home, at.x, at.y);
            tryCompare(findChild(home, "folder"), "opacity", 1);
            tryCompare(findChild(home, "folderCard"), "scale", 1);
            const birch = findChild(home, "folder app birch.desktop");
            drag(birch.mapToItem(home, birch.width / 2, 20), Qt.point(170, 390));
            tryCompare(findChild(home, "scrim"), "opacity", 0);
            // What the pointer's grab is lost to.
            findChild(birch, "press").canceled();
            verify(!findChild(home, "carried").visible);
            tryCompare(findChild(home, "scrim"), "opacity", 1);
            compare(home.openFolder, folder);
            mouseRelease(home, 170, 390);
            verify(/\{[^}]*Birch/.test(HomeLayout.describe()), HomeLayout.describe());
            home.closeFolder();
            tryCompare(home, "folderShown", false);
            home.editing = false;
            HomeLayout.reset();
        }

        // The dock's own list: a place among the pinned apps that show.
        function test_a_places_in_the_dock() {
            for (const id of DockApps.pinned.slice())
                DockApps.unpin(id);
            for (const id of ["alder", "birch", "cedar"])
                DockApps.pin(id + ".desktop");
            verify(DockApps.place("cedar.desktop", 0));
            compare(DockApps.pinned.join(" "), "cedar.desktop alder.desktop birch.desktop");
            verify(DockApps.place("cedar.desktop", 2));
            compare(DockApps.pinned.join(" "), "alder.desktop birch.desktop cedar.desktop");
            verify(DockApps.place("elm.desktop", 1));
            compare(DockApps.pinned.join(" "), "alder.desktop elm.desktop birch.desktop cedar.desktop");
            compare(DockApps.count, 4);
            verify(!DockApps.place("appid:none", 0));
            verify(!DockApps.place("alder.desktop", -1));
            for (const id of DockApps.pinned.slice())
                DockApps.unpin(id);
            compare(DockApps.count, 0);
        }

        // Onto the dock: it is there, and no longer here. Beside the dock it
        // stays, and a folder stays too.
        function test_b_drop_on_the_dock() {
            HomeLayout.reset();
            home.dockArea = Qt.rect(100, 340, 140, 50);
            wait(0);
            drag(middle(cell("cedar")), Qt.point(20, 365));
            verify(!home.overDock);
            mouseRelease(home, 20, 365);
            compare(DockApps.pinned.indexOf("cedar.desktop"), -1);

            drag(middle(cell("cedar")), Qt.point(170, 365));
            verify(home.overDock);
            mouseRelease(home, 170, 365);
            verify(!home.overDock);
            verify(DockApps.pinned.indexOf("cedar.desktop") >= 0);
            verify(HomeLayout.describe().indexOf("Cedar") < 0, HomeLayout.describe());
            compare(DockApps.describe("cedar.desktop").pinned, true);
            DockApps.unpin("cedar.desktop");
            verify(HomeLayout.describe().indexOf("Cedar") >= 0, HomeLayout.describe());

            HomeLayout.makeFolder("app:alder.desktop", "app:birch.desktop");
            HomeLayout.commit();
            wait(0);
            // An app in a folder has the menu too.
            home.editing = false;
            menuAsked.clear();
            const inFolder = HomeLayout.keyAt(0, 0);
            const folderAt = middle(findChild(home, "cell " + inFolder));
            mouseClick(home, folderAt.x, folderAt.y, Qt.RightButton);
            compare(menuAsked.count, 0);
            mouseClick(home, folderAt.x, folderAt.y);
            tryCompare(findChild(home, "folder"), "opacity", 1);
            const alder = findChild(home, "folder app alder.desktop");
            mouseClick(alder, alder.width / 2, alder.height / 3, Qt.RightButton);
            compare(menuAsked.count, 1);
            compare(menuAsked.signalArguments[0][0], "alder.desktop");
            home.closeFolder();
            tryCompare(home, "folderShown", false);
            const folder = HomeLayout.keyAt(0, 0);
            verify(HomeLayout.isFolder(folder), folder);
            drag(middle(findChild(home, "cell " + folder)), Qt.point(170, 365));
            verify(!home.overDock);
            mouseRelease(home, 170, 365);
            verify(HomeLayout.isFolder(HomeLayout.keyAt(0, HomeLayout.itemCount(0) - 1))
                   || HomeLayout.isFolder(folder));
            home.editing = false;
            home.dockArea = Qt.rect(0, 0, 0, 0);
        }

        function cleanupTestCase() {
            HomeLayout.reset();
        }
    }
}
