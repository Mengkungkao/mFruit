// An open folder in a window of its own, in front of the apps (HomeFolder):
// the home screen gives its folder to an item elsewhere, which stands for
// that window here. It fades in once the window can be seen, takes the
// keyboard while it is open, and lets taps through while it fades away.
//
// The files run in the order of their names, in one program: this one after
// tst_home.qml, which sees the icons before their pictures are loaded.
import QtQuick
import QtTest
import MFruit
import MFruit.Shell
import "../.."

Item {
    id: root

    width: 340
    height: 640

    HomeScreen {
        id: home

        width: 340
        height: 400
        topInset: 32
        bottomInset: 80
        folderLayer: front
        folderReady: root.seen
    }

    // The window in front: under the status bar, smaller than the screen.
    Item {
        id: front

        y: 40
        width: 340
        height: 360
    }

    // Whether that window can be seen yet.
    property bool seen: true

    TestCase {
        name: "Folder"
        when: windowShown

        property string key: ""
        property bool reducedBefore: false

        SignalSpy {
            id: launched

            target: home
            signalName: "launched"
        }

        function initTestCase() {
            reducedBefore = Theme.reduceMotion;
        }

        function init() {
            Theme.reduceMotion = false;
            root.seen = true;
            home.editing = false;
            HomeLayout.reset();
            key = HomeLayout.makeFolder("app:birch.desktop", "app:cedar.desktop");
            HomeLayout.commit();
            verify(key !== "");
            launched.clear();
        }

        function cleanup() {
            home.closeFolder();
            tryCompare(home, "folderShown", false);
        }

        function cleanupTestCase() {
            Theme.reduceMotion = reducedBefore;
            HomeLayout.reset();
        }

        function view() {
            const found = findChild(home, "folder");
            verify(found);
            return found;
        }

        // Opens the folder with a tap on its icon.
        function openIt() {
            const cell = findChild(home, "cell " + key);
            verify(cell);
            mouseClick(cell, cell.width / 2, Theme.space.xxs + home.iconSize / 2);
            compare(home.openFolder, key);
        }

        function test_it_shows_in_the_window_in_front() {
            verify(!home.folderShown);
            openIt();
            verify(home.folderShown);
            compare(view().parent, front);
            compare(view().width, front.width);
            compare(view().height, front.height);
            tryCompare(view(), "opacity", 1);
            // An app in it starts, and that closes it.
            const app = findChild(view(), "folder app cedar.desktop");
            mouseClick(app, app.width / 2, Theme.space.xxs + home.iconSize / 2);
            compare(launched.count, 1);
            compare(launched.signalArguments[0][0], "cedar.desktop");
            compare(home.openFolder, "");
            tryCompare(home, "folderShown", false);
        }

        // The window takes a moment to come: the fade waits for it, or its
        // first half would be missed.
        function test_it_fades_in_once_the_window_can_be_seen() {
            root.seen = false;
            openIt();
            verify(home.folderShown);
            wait(300);
            verify(view().opacity < 0.01, view().opacity);
            const card = findChild(view(), "folderCard");
            verify(card.scale < 1);
            root.seen = true;
            verify(view().opacity < 1); // not all at once
            tryCompare(view(), "opacity", 1);
            tryCompare(card, "scale", 1);
        }

        // Drawn before it can be seen, too faint for that: the fade has
        // nothing left to prepare.
        function test_it_is_drawn_before_it_fades_in() {
            root.seen = false;
            openIt();
            verify(view().visible);
            verify(view().opacity > 0.001 && view().opacity < 0.004, view().opacity);
        }

        // Pictures that take their time: it waits for them, and not for
        // long.
        function test_it_waits_a_moment_for_the_pictures() {
            HomeLayout.reset();
            key = HomeLayout.makeFolder("app:birch.desktop", "app:alder.desktop"); // Alder has one
            HomeLayout.commit();
            view().patience = 10000;
            openIt();
            verify(!view().loaded);
            verify(view().opacity < 0.01, view().opacity);
            tryVerify(() => view().loaded);
            const icon = findChild(findChild(view(), "folder app alder.desktop"), "icon");
            verify(icon.showsPicture);
            tryCompare(view(), "opacity", 1);
            home.closeFolder();
            tryCompare(home, "folderShown", false);
            // One that never comes.
            view().patience = 10000;
            ignoreWarning(/Cannot open: file:\/\/\/nowhere.png/);
            icon.source = "file:///nowhere.png";
            openIt();
            verify(!view().loaded);
            verify(view().opacity < 0.01, view().opacity);
            view().patience = 100;
            tryCompare(view(), "opacity", 1);
            view().patience = 250;
        }

        // Closed before the window came: there is nothing to fade out.
        function test_closed_before_the_window_came() {
            root.seen = false;
            openIt();
            home.closeFolder();
            compare(home.openFolder, "");
            verify(!home.folderShown);
        }

        // It fades out in place, with its apps, and takes no more taps.
        function test_it_fades_out() {
            openIt();
            tryCompare(view(), "opacity", 1);
            mouseClick(front, 6, 6); // beside the card
            compare(home.openFolder, "");
            verify(!view().enabled);
            verify(home.folderShown);
            verify(findChild(view(), "folder app cedar.desktop"));
            verify(view().opacity > 0); // not all at once
            tryCompare(home, "folderShown", false);
            compare(view().opacity, 0);
        }

        // The second click of a double click lands beside the card: the
        // folder stays.
        function test_a_double_click_opens_it_and_leaves_it_open() {
            root.seen = false;
            openIt();
            mouseClick(front, 6, 6);
            compare(home.openFolder, key);
            root.seen = true;
            tryCompare(view(), "opacity", 1);
            mouseClick(front, 6, 6);
            compare(home.openFolder, "");
        }

        function test_escape_closes_it() {
            openIt();
            verify(view().activeFocus);
            keyClick(Qt.Key_Escape);
            compare(home.openFolder, "");
        }

        // Escape while the name is typed leaves the name as it was, and the
        // folder open; once more closes it.
        function test_escape_leaves_the_name_first() {
            home.editing = true;
            openIt();
            tryCompare(view(), "opacity", 1);
            const title = findChild(view(), "folderName");
            const name = title.text;
            verify(name !== "");
            mouseClick(title);
            verify(title.activeFocus);
            title.selectAll();
            keyClick(Qt.Key_P);
            compare(title.text, "p");
            keyClick(Qt.Key_Escape);
            compare(home.openFolder, key);
            compare(title.text, name);
            verify(!title.activeFocus);
            verify(HomeLayout.describe().includes(name + "{"), HomeLayout.describe());
            keyClick(Qt.Key_Escape);
            compare(home.openFolder, "");
        }

        // Return ends the name; Escape then closes the folder.
        function test_return_ends_the_name() {
            home.editing = true;
            openIt();
            tryCompare(view(), "opacity", 1);
            const title = findChild(view(), "folderName");
            mouseClick(title);
            title.selectAll();
            keyClick(Qt.Key_P);
            keyClick(Qt.Key_Return);
            verify(HomeLayout.describe().includes("p{"), HomeLayout.describe());
            verify(!title.activeFocus);
            keyClick(Qt.Key_Escape);
            compare(home.openFolder, "");
        }

        // Something else opens while an app is dragged: the folder closes,
        // and the app is where it was.
        function test_closed_while_an_app_is_dragged() {
            openIt();
            tryCompare(view(), "opacity", 1);
            const layout = HomeLayout.describe();
            const app = findChild(view(), "folder app cedar.desktop");
            const x = app.x, y = app.y;
            const from = Qt.point(app.width / 2, Theme.space.xxs + home.iconSize / 2);
            mousePress(app, from.x, from.y);
            wait(600); // press and hold
            mouseMove(front, front.width / 2, 20, -1, Qt.LeftButton);
            verify(app.dragging);
            verify(app.y !== y);
            home.closeFolder();
            mouseRelease(front, front.width / 2, 20);
            compare(HomeLayout.describe(), layout);
            tryCompare(home, "folderShown", false);
            home.editing = false;
            openIt();
            tryCompare(findChild(view(), "folder app cedar.desktop"), "x", x);
            tryCompare(findChild(view(), "folder app cedar.desktop"), "y", y);
        }

        // With the on-screen keyboard up the window is lower: the card stays
        // inside it.
        function test_it_fits_a_lower_window() {
            openIt();
            tryCompare(view(), "opacity", 1);
            front.height = 200;
            const card = findChild(view(), "folderCard");
            verify(card.y >= 0 && card.y + card.height <= 200, card.y + " " + card.height);
            front.height = 360;
        }

        // Without a window in front it shows over the home screen, as before.
        function test_over_the_home_screen_with_no_window() {
            home.folderLayer = null;
            openIt();
            compare(view().parent, home);
            compare(view().height, home.height);
            home.closeFolder();
            tryCompare(home, "folderShown", false);
            home.folderLayer = front;
        }
    }
}
