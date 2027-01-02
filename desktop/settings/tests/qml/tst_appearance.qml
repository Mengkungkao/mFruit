// The Appearance page with the mouse and the keyboard, against GNOME's
// settings in memory (mockLook of tst_qml.cpp): the value in the list, light
// and dark, the accent colours, the wallpapers and a picture of one's own
// (the chooser for it is in tst_picturechooser.qml).
import QtQuick
import QtTest
import MFruit
import MFruit.Settings

Item {
    id: root

    width: 760
    height: 900

    Component {
        id: settings

        SettingsView {
            anchors.fill: parent
            focus: true
        }
    }

    TestCase {
        name: "Appearance"
        when: windowShown

        property SettingsView view: null

        function find(name, parent) {
            const found = findChild(parent ?? view, name);
            verify(found !== null, "no " + name);
            return found;
        }

        // Settings, opened at path.
        function start(path) {
            view = createTemporaryObject(settings, root, { startPath: path });
            verify(view !== null);
            tryCompare(view, "settled", true);
            return view.topPage;
        }

        // The page, once its groups are laid out.
        function startPage() {
            const page = start("appearance");
            tryVerify(() => find("item-wallpaper").y > find("item-accent").y + 40
                            && find("item-accent").y > find("item-mode").y + 40);
            // Its tiles can be tapped once each has its place.
            tryVerify(() => find("mode-dark").x > find("mode-light").width
                            && find("accent-blue").x < find("accent-slate").x
                            && find("wallpaper-hills").height > find("preview", find("wallpaper-hills")).height);
            return page;
        }

        // Scrolled to, as the person would.
        function click(name) {
            const item = find(name);
            view.topPage.reveal(item);
            mouseClick(item);
        }

        function sameColor(a, b) {
            return Qt.colorEqual(a, b);
        }

        function takeKeyboard() {
            root.Window.window.requestActivate();
            tryVerify(() => root.Window.window.activeFocusItem !== null);
        }

        function init() {
            Theme.reduceMotion = true;
            mockLook.reset();
            takeKeyboard();
            root.width = 760;
        }

        function cleanup() {
            Theme.reduceMotion = false;
        }

        function test_light_or_dark_in_the_list() {
            root.width = 700; // one column
            start("");
            compare(find("page-appearance").value, "Light");
            mockLook.setDark(true);
            tryCompare(find("page-appearance"), "value", "Dark");
            mouseClick(find("page-appearance"));
            tryCompare(view, "settled", true);
            verify(find("mode-dark").checked);
        }

        function test_choose_dark() {
            startPage();
            verify(find("mode-light").checked);
            verify(!find("mode-dark").checked);
            verify(!Theme.dark);
            mouseClick(find("mode-dark"));
            tryVerify(() => mockLook.dark());
            tryVerify(() => find("mode-dark").checked);
            verify(!find("mode-light").checked);
            // Settings itself changes with it.
            tryVerify(() => Theme.dark);
            mouseClick(find("mode-light"));
            tryVerify(() => !Theme.dark);
            verify(!mockLook.dark());
        }

        function test_dark_from_control_centre() {
            startPage();
            mockLook.setDark(true);
            tryVerify(() => find("mode-dark").checked);
            tryVerify(() => Theme.dark);
        }

        function test_choose_an_accent() {
            startPage();
            compare(Theme.accents.length, 9);
            for (const accent of Theme.accents) {
                const tile = find("accent-" + accent.name);
                compare(tile.checked, accent.name === "orange");
                verify(sameColor(find("circle", tile).color, accent.accent), accent.name);
            }
            click("accent-blue");
            tryVerify(() => mockLook.accent() === "blue");
            tryVerify(() => find("accent-blue").checked);
            verify(!find("accent-orange").checked);
            tryCompare(Theme, "accent", "blue");
            verify(sameColor(Theme.color.accent, Theme.lightAccent.accent));
            // The two pictures of the desktop have it, each its own.
            verify(sameColor(find("preview", find("mode-light")).accent, Theme.lightAccent.accent));
            verify(sameColor(find("preview", find("mode-dark")).accent, Theme.darkAccent.accent));
            // The circles are those of the scheme in use.
            mockLook.setDark(true);
            tryVerify(() => sameColor(find("circle", find("accent-blue")).color, Theme.darkAccent.accent));
        }

        function test_choose_a_wallpaper() {
            startPage();
            verify(find("wallpaper-accent").checked);
            verify(findChild(view, "wallpaper-picture") === null);
            click("wallpaper-hills");
            tryVerify(() => find("wallpaper-hills").checked);
            verify(!find("wallpaper-accent").checked);
            compare(mockLook.wallpaper(false), mockLook.drawing("hills-light.svg"));
            compare(mockLook.wallpaper(true), mockLook.drawing("hills-dark.svg"));
            // The two pictures of the desktop have it, each its own.
            compare(find("preview", find("mode-light")).picture, mockLook.drawing("hills-light.svg"));
            compare(find("preview", find("mode-dark")).picture, mockLook.drawing("hills-dark.svg"));
            // The tiles show how it will look now.
            compare(find("preview", find("wallpaper-citrus")).picture, mockLook.drawing("citrus-light.svg"));
            mockLook.setDark(true);
            tryCompare(find("preview", find("wallpaper-citrus")), "picture", mockLook.drawing("citrus-dark.svg"));
            tryVerify(() => find("preview", find("wallpaper-citrus")).showsPicture);
            click("wallpaper-accent");
            tryVerify(() => find("wallpaper-accent").checked);
            compare(mockLook.wallpaper(false), "");
            compare(find("preview", find("mode-light")).picture, "");
        }

        // The button at the top right of a sheet.
        function doneButton(sheet) {
            const look = item => item.text === sheet.doneText && item.visible ? item
                : Array.from(item.children).reduce((found, child) => found ?? look(child), null);
            const button = look(sheet.panel);
            verify(button !== null, "no " + sheet.doneText);
            return button;
        }

        // Taps a picture in the chooser.
        function show(page, name) {
            click("choosePicture");
            tryVerify(() => page.chooser !== null && page.chooser.visible);
            // Once it has come up.
            tryCompare(page.chooser.panel, "y", page.chooser.height - page.chooser.panel.height);
            tryVerify(() => findChild(page.chooser, "entry-" + name) !== null);
            wait(50);
            mouseClick(find("entry-" + name, page.chooser));
            verify(page.chooser.opened);
        }

        // And takes it.
        function pick(page, name) {
            show(page, name);
            mouseClick(doneButton(page.chooser));
            compare(page.chooser.selectedFile, mockLook.picture(name));
            verify(view.appearance.busy);
            verify(!find("choosePicture").enabled);
            tryVerify(() => !page.chooser.visible);
        }

        function test_choose_a_picture() {
            const page = startPage();
            pick(page, "photo.png");
            compare(page.chooser.nameFilters, view.appearance.nameFilters);
            compare(page.chooser.currentFolder, view.appearance.startFolder);
            tryVerify(() => findChild(view, "wallpaper-picture") !== null && find("wallpaper-picture").checked);
            compare(mockLook.copies().length, 1);
            verify(!page.messageAlert.opened);
            compare(find("preview", find("mode-dark")).picture, mockLook.wallpaper(true));
            tryVerify(() => find("preview", find("wallpaper-picture")).showsPicture);
            // Another goes in the same place.
            tryCompare(find("choosePicture"), "enabled", true);
            const before = mockLook.wallpaper(false).toString();
            pick(page, "photo.png");
            tryVerify(() => mockLook.wallpaper(false).toString() !== before);
            compare(mockLook.copies().length, 1);
        }

        function test_no_picture_after_all() {
            const page = startPage();
            click("choosePicture");
            tryVerify(() => page.chooser !== null && page.chooser.visible);
            page.chooser.reject();
            tryVerify(() => !page.chooser.visible);
            compare(mockLook.wallpaper(false), "");
            compare(mockLook.copies().length, 0);
            verify(find("choosePicture").activeFocus);
        }

        // One that cannot be read after all, from the chooser: the message has
        // the keyboard, and gives it back.
        function test_no_picture_from_the_chooser() {
            const page = startPage();
            show(page, "text.png");
            tryCompare(page.chooser, "doneEnabled", false);
            // As if it had been one until now.
            page.chooser.close();
            page.chooser.accepted();
            tryVerify(() => page.messageAlert.opened);
            tryVerify(() => !page.chooser.visible);
            keyClick(Qt.Key_Return);
            tryVerify(() => !page.messageAlert.opened);
        }

        function test_a_file_that_is_no_picture() {
            const page = startPage();
            view.appearance.choosePicture(mockLook.picture("text.png"));
            tryVerify(() => page.messageAlert.opened);
            verify(page.messageAlert.message.includes("text.png"));
            verify(find("wallpaper-accent").checked);
            keyClick(Qt.Key_Return);
            tryVerify(() => !page.messageAlert.opened);
            tryCompare(find("choosePicture"), "enabled", true);
        }

        // After a message the keyboard is where it was.
        function test_keyboard_after_a_message_data() {
            return [{ tag: "choosePicture" }, { tag: "accent-red" }, { tag: "mode-dark" }];
        }

        function test_keyboard_after_a_message(data) {
            const page = startPage();
            find(data.tag).forceActiveFocus();
            view.appearance.choosePicture(mockLook.picture("text.png"));
            tryVerify(() => page.messageAlert.opened);
            keyClick(Qt.Key_Return);
            tryVerify(() => !page.messageAlert.visible);
            verify(find(data.tag).activeFocus);
        }

        function test_keyboard() {
            startPage();
            // It starts at light or dark, on the one in use; the arrow keys
            // go along, and nothing changes until Space or Enter.
            tryVerify(() => find("mode-light").activeFocus);
            keyClick(Qt.Key_Right);
            verify(find("mode-dark").activeFocus);
            verify(find("mode-dark").visualFocus);
            verify(!mockLook.dark());
            keyClick(Qt.Key_Right);
            verify(find("mode-dark").activeFocus);
            keyClick(Qt.Key_Space);
            tryVerify(() => mockLook.dark());
            verify(find("mode-dark").activeFocus);
            // One Tab goes to the next group, on the one in use.
            keyClick(Qt.Key_Tab);
            verify(find("accent-orange").activeFocus);
            keyClick(Qt.Key_Left);
            keyClick(Qt.Key_Return);
            tryVerify(() => mockLook.accent() === "yellow");
            keyClick(Qt.Key_Tab);
            verify(find("wallpaper-accent").activeFocus);
            keyClick(Qt.Key_Right);
            keyClick(Qt.Key_Right);
            verify(find("wallpaper-hills").activeFocus);
            keyClick(Qt.Key_Tab);
            verify(find("choosePicture").activeFocus);
            // Back again, on the one in use: hills was not chosen.
            keyClick(Qt.Key_Backtab);
            verify(find("wallpaper-accent").activeFocus);
            keyClick(Qt.Key_Backtab);
            verify(find("accent-yellow").activeFocus);
            keyClick(Qt.Key_Backtab);
            verify(find("mode-dark").activeFocus);
        }

        function test_dark_elsewhere_keeps_the_keyboard() {
            startPage();
            keyClick(Qt.Key_Tab);
            verify(find("accent-orange").activeFocus);
            // The circles are others in dark: the keyboard goes to the new one.
            mockLook.setDark(true);
            tryVerify(() => Theme.dark);
            tryVerify(() => find("accent-orange").activeFocus);
            keyClick(Qt.Key_Right);
            verify(find("accent-red").activeFocus);
        }

        function test_up_and_down() {
            // Two wallpapers beside each other, the third under the first.
            root.width = 480;
            startPage();
            const grid = find("wallpaperGrid");
            tryCompare(grid, "columns", 2);
            const first = find("wallpaper-accent");
            first.forceActiveFocus(Qt.TabFocusReason);
            keyClick(Qt.Key_Down);
            verify(find("wallpaper-hills").activeFocus);
            // Nothing under it.
            keyClick(Qt.Key_Down);
            verify(find("wallpaper-hills").activeFocus);
            keyClick(Qt.Key_Up);
            verify(first.activeFocus);
            keyClick(Qt.Key_Up);
            verify(first.activeFocus);
            // What the keyboard is on is on the screen.
            const page = view.topPage;
            keyClick(Qt.Key_Down);
            tryVerify(() => {
                const y = find("wallpaper-hills").mapToItem(page.flickable, 0, 0).y;
                return y >= 0 && y + find("wallpaper-hills").height <= page.flickable.height;
            });
        }

        function test_everything_fits_data() {
            return [{ tag: "narrow", width: 400 }, { tag: "wide", width: 1200 }];
        }

        function test_everything_fits(data) {
            root.width = data.width;
            startPage();
            for (const name of ["mode-light", "mode-dark", "accent-blue", "accent-slate", "wallpaper-accent",
                                "wallpaper-hills"]) {
                const tile = find(name);
                const x = tile.mapToItem(view, 0, 0).x;
                tryVerify(() => tile.mapToItem(view, 0, 0).x >= 0
                                && tile.mapToItem(view, tile.width, 0).x <= data.width, 1000, name);
            }
        }

        function test_opened_at_the_wallpaper() {
            const page = start("appearance/wallpaper");
            tryCompare(page, "highlightedItem", "wallpaper");
        }

        function test_screen_readers() {
            startPage();
            const tile = find("accent-blue");
            compare(tile.Accessible.role, Accessible.RadioButton);
            compare(tile.Accessible.name, "Blue");
            verify(!tile.Accessible.checked);
            compare(find("mode-dark").Accessible.name, "Dark");
            compare(find("wallpaper-hills").Accessible.name, "Hills");
            verify(find("wallpaper-accent").Accessible.checked);
        }
    }
}
