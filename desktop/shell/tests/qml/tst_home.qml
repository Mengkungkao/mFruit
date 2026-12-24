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
            verify(home.wantsKeyboard);
            const app = findChild(home, "folder app cedar.desktop");
            verify(app);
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

        function cleanupTestCase() {
            HomeLayout.reset();
        }
    }
}
