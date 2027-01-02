// The Display page with the mouse and the keyboard, against the tests' own
// compositor (mockScreens of tst_qml.cpp): the resolution in the list, the
// screens and their settings, choosing one, and the question whether to keep
// it, answered, left alone and walked away from.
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
        name: "Display"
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

        function plugDell() {
            mockScreens.plug("HDMI-A-1", "Dell Inc.|DELL U2415|7MT0",
                             ["1920x1080@60000", "1920x1200@59950!", "1920x1080@50000", "1280x720@60000"]);
        }

        // The page with one screen, or two.
        function startWithScreens(two) {
            plugDell();
            if (two)
                mockScreens.plug("HDMI-A-2", "", ["1280x1024@60020!"]);
            const page = start("display");
            tryCompare(view.display.screens, "count", two ? 2 : 1);
            tryVerify(() => findChild(page, "screen-HDMI-A-1") !== null);
            // The rows can be tapped once each screen has its place.
            const first = find("screen-HDMI-A-1");
            tryVerify(() => first.height > row("rotation").y && row("rotation").y > 0);
            if (two)
                tryVerify(() => find("screen-HDMI-A-2").y > first.y + first.height);
            return page;
        }

        function row(setting, screen) {
            return find("item-" + setting, find("screen-" + (screen ?? "HDMI-A-1")));
        }

        // Opens a setting's sheet and gives its choices, by their text.
        function open(setting) {
            const sheet = find("choiceSheet");
            // The one before has gone, and takes no more taps.
            tryCompare(sheet, "visible", false);
            mouseClick(row(setting));
            tryCompare(sheet, "opened", true);
            const list = find("choiceList");
            tryVerify(() => list.count > 0);
            // A tap counts where the sheet comes to rest.
            tryVerify(() => Math.abs(sheet.panel.y - sheet.panel.restY) < 0.5);
            list.forceLayout();
            return list;
        }

        function texts(list) {
            const all = [];
            for (let i = 0; i < list.count; ++i)
                all.push(list.model[i].text + (list.model[i].current ? " *" : ""));
            return all.join(", ");
        }

        function choose(setting, text) {
            const list = open(setting);
            const index = list.model.findIndex(choice => choice.text === text);
            verify(index >= 0, text);
            list.positionViewAtIndex(index, ListView.Contain);
            mouseClick(list.itemAtIndex(index));
            tryCompare(find("choiceSheet"), "opened", false);
        }

        function init() {
            root.width = 760;
            Theme.reduceMotion = true;
            mockScreens.reset();
        }

        function cleanup() {
            Theme.reduceMotion = false;
            compare(mockScreens.mistakes(), "");
        }

        function test_in_the_list_and_on_the_page() {
            root.width = 700; // one column
            plugDell();
            start("");
            tryCompare(find("page-display"), "value", "1920 \u00d7 1080");
            mouseClick(find("page-display"));
            tryCompare(view, "settled", true);
            tryVerify(() => findChild(view.topPage, "screen-HDMI-A-1") !== null);
            compare(find("screen-HDMI-A-1").header, "DELL U2415");
            compare(row("resolution").value, "1920 \u00d7 1080");
            compare(row("refresh").value, "60 Hz");
            compare(row("scale").value, "100%");
            compare(row("rotation").value, "Standard");
            verify(!find("noScreen").visible);
        }

        function test_two_screens() {
            root.width = 700; // one column
            startWithScreens(true);
            compare(find("page-display").value, "2 screens");
            tryCompare(find("item-arrangement"), "visible", true);
            compare(find("screen-HDMI-A-2").header, "HDMI 2");
            compare(row("resolution", "HDMI-A-2").value, "1280 \u00d7 1024");
            // Only one resolution: nothing opens, and Tab goes past it.
            compare(row("resolution", "HDMI-A-2").accessory, ListRow.None);
            mouseClick(row("resolution", "HDMI-A-2"));
            verify(!find("choiceSheet").opened);
            compare(row("scale", "HDMI-A-2").accessory, ListRow.Chevron);
        }

        function test_choose_a_scale() {
            startWithScreens();
            compare(texts(open("scale")), "100% *, 125%, 150%, 175%, 200%");
            compare(find("choiceSheet").title, "Scale");
            keyClick(Qt.Key_Escape);
            tryCompare(find("choiceSheet"), "opened", false);
            verify(row("scale").activeFocus);
            compare(mockScreens.applied(), 0);
            choose("scale", "150%");
            tryCompare(row("scale"), "value", "150%");
            // It is kept, and nothing is asked.
            tryVerify(() => mockScreens.saved().includes(" scale 1.5 "));
            verify(!find("keepAlert").opened);
        }

        function test_keyboard() {
            startWithScreens();
            // The first row has the keyboard.
            tryVerify(() => row("resolution").activeFocus);
            keyClick(Qt.Key_Tab);
            verify(row("refresh").activeFocus);
            keyClick(Qt.Key_Tab);
            verify(row("scale").activeFocus);
            keyClick(Qt.Key_Return);
            tryCompare(find("choiceSheet"), "opened", true);
            // It starts on the one in use.
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Return);
            tryCompare(row("scale"), "value", "125%");
            tryVerify(() => row("scale").activeFocus);
        }

        function test_keyboard_starts_where_there_is_a_choice() {
            // One resolution and one rate, as a panel on DSI has.
            mockScreens.plug("DSI-1", "", ["1280x800@60000!"]);
            const page = start("display");
            tryVerify(() => findChild(page, "screen-DSI-1") !== null);
            tryVerify(() => row("scale", "DSI-1").activeFocus);
            keyClick(Qt.Key_Tab);
            verify(row("rotation", "DSI-1").activeFocus);
            keyClick(Qt.Key_Return);
            tryCompare(find("choiceSheet"), "opened", true);
        }

        function test_keep_a_resolution() {
            startWithScreens();
            compare(texts(open("resolution")), "1920 \u00d7 1200, 1920 \u00d7 1080 *, 1280 \u00d7 720");
            keyClick(Qt.Key_Escape);
            choose("resolution", "1280 \u00d7 720");
            const alert = find("keepAlert");
            tryCompare(alert, "opened", true);
            compare(alert.title, "Keep This Resolution?");
            compare(alert.message, "The screen goes back to how it was in 20 seconds.");
            compare(alert.buttons.map(b => b.text).join(), "Go Back,Keep");
            compare(mockScreens.saved(), "");
            // The Enter that chose it, still held down, is no answer.
            keyClick(Qt.Key_Return);
            verify(alert.opened);
            tryCompare(alert, "message", "The screen goes back to how it was in 19 seconds.", 2000);
            keyClick(Qt.Key_Return);
            tryCompare(alert, "opened", false);
            tryVerify(() => mockScreens.saved().includes(" mode 1280x720@60.000Hz "));
            compare(row("resolution").value, "1280 \u00d7 720");
            verify(row("resolution").activeFocus);
        }

        function test_go_back() {
            startWithScreens();
            choose("rotation", "90\u00b0");
            const alert = find("keepAlert");
            tryCompare(alert, "opened", true);
            compare(alert.title, "Keep This Rotation?");
            compare(row("rotation").value, "90\u00b0");
            // Escape answers the question and does not leave the page.
            keyClick(Qt.Key_Escape);
            tryCompare(alert, "opened", false);
            tryCompare(row("rotation"), "value", "Standard");
            compare(view.navigator.depth, 2);
            compare(mockScreens.saved(), "");
        }

        function test_no_answer() {
            startWithScreens();
            view.display.secondsToAnswer = 2;
            choose("refresh", "50 Hz");
            const alert = find("keepAlert");
            tryCompare(alert, "opened", true);
            compare(alert.title, "Keep This Refresh Rate?");
            tryCompare(alert, "message", "The screen goes back to how it was in 1 second.", 2000);
            tryCompare(alert, "opened", false, 2000);
            tryCompare(row("refresh"), "value", "60 Hz");
            compare(mockScreens.saved(), "");
        }

        function test_refused() {
            startWithScreens();
            mockScreens.refuse(1);
            choose("resolution", "1280 \u00d7 720");
            const alert = find("messageAlert");
            tryCompare(alert, "opened", true);
            compare(alert.message, "The screen did not accept that setting. It stays as it was.");
            keyClick(Qt.Key_Return);
            tryCompare(alert, "opened", false);
            compare(row("resolution").value, "1920 \u00d7 1080");
        }

        // A monitor and a TV, which have two sizes in common.
        function startWithTv(path) {
            plugDell();
            mockScreens.plug("HDMI-A-2", "Acme|TV|1", ["3840x2160@30000!", "1920x1080@60000", "1280x720@60000"]);
            const page = start(path ?? "display");
            tryCompare(view.display.screens, "count", 2);
            tryVerify(() => findChild(page, "arrange-extend") !== null);
            tryVerify(() => find("arrange-extend").width > 0 && find("place-HDMI-A-2").width > 0);
            tryVerify(() => find("mainScreens").y > find("item-place").y + 100);
            return page;
        }

        function tile(arrangement) {
            return find("arrange-" + arrangement);
        }

        function test_one_screen_has_nothing_to_arrange() {
            startWithScreens();
            verify(!find("item-arrangement").visible);
            verify(!find("item-place").visible);
            verify(!find("mainScreens").visible);
            // A second one comes, and goes.
            mockScreens.plug("HDMI-A-2", "", ["1920x1080@60000!"]);
            tryCompare(find("item-arrangement"), "visible", true);
            verify(tile("extend").checked);
            mockScreens.unplug("HDMI-A-2");
            tryCompare(find("item-arrangement"), "visible", false);
        }

        function test_duplicate() {
            startWithTv();
            compare(["extend", "duplicate", "only:HDMI-A-1", "only:HDMI-A-2"].map(a => tile(a).text).join(),
                    "Extend,Duplicate,DELL U2415 Only,TV Only");
            compare(["extend", "duplicate", "only:HDMI-A-1", "only:HDMI-A-2"].filter(a => tile(a).checked).join(),
                    "extend");
            verify(find("item-place").visible);
            const wasTile = tile("duplicate");
            mouseClick(tile("duplicate"));
            const alert = find("keepAlert");
            tryCompare(alert, "opened", true);
            compare(alert.title, "Keep This Arrangement?");
            compare(alert.message, "The screens go back to how they were in 20 seconds.");
            compare(mockScreens.state("HDMI-A-1"), "1920x1080@60000 at 0,0 scale 1 transform 0");
            compare(mockScreens.state("HDMI-A-2"), "1920x1080@60000 at 0,0 scale 1 transform 0");
            verify(tile("duplicate").checked);
            // The same tile: nothing on the page was made anew.
            compare(tile("duplicate"), wasTile);
            // They stand nowhere beside each other now.
            verify(!find("item-place").visible);
            tryVerify(() => alert.armed, 2000);
            keyClick(Qt.Key_Return);
            tryCompare(alert, "opened", false);
            tryVerify(() => mockScreens.saved().includes(" mode 1920x1080@60.000Hz position 0,0 "));
            verify(tile("duplicate").activeFocus);
            // Both have the sizes they share, and one changes the other.
            compare(texts(open("resolution")), "1920 \u00d7 1080 *, 1280 \u00d7 720");
            keyClick(Qt.Key_Escape);
            choose("scale", "150%");
            tryCompare(row("scale", "HDMI-A-2"), "value", "150%");
        }

        // The HAT Plus, turned by 270 degrees, to the right of a monitor.
        function startWithTheHat(turned) {
            mockScreens.plug("HDMI-A-1", "GWD|ARZOPA|1", ["1920x1080@60000!"]);
            mockScreens.plug("DSI-1", "", ["480x640@70981!"]);
            mockScreens.set("DSI-1", "transform", turned);
            start("display");
            tryCompare(view.display.screens, "count", 2);
            tryVerify(() => findChild(view, "arrange-only:DSI-1") !== null);
            tryVerify(() => view.display.shapes.find(shape => shape.builtIn).width === (turned % 2 ? 640 : 480));
            tryVerify(() => tile("extend").width > 0);
        }

        // The small pictures have the screens' own shapes and places, the
        // same in each.
        function test_pictures_of_the_screens_data() {
            return [{ tag: "upright", turned: 0 }, { tag: "90", turned: 1 }, { tag: "180", turned: 2 }, { tag: "270", turned: 3 }];
        }

        function test_pictures_of_the_screens(data) {
            startWithTheHat(data.turned);
            const hatAt = view.display.shapes.findIndex(shape => shape.builtIn);
            const right = view.display.shapes[hatAt].x > view.display.shapes[1 - hatAt].x;
            for (const name of ["extend", "duplicate", "only:HDMI-A-1", "only:DSI-1"]) {
                const hat = find("screen-" + hatAt, tile(name));
                const monitor = find("screen-" + (1 - hatAt), tile(name));
                fuzzyCompare(hat.width / hat.height, data.turned % 2 ? 4 / 3 : 3 / 4, 0.06);
                fuzzyCompare(monitor.width / monitor.height, 16 / 9, 0.06);
                verify(hat.width < monitor.width);
                compare(hat.x > monitor.x, right);
                verify(right ? hat.x >= monitor.x + monitor.width : monitor.x >= hat.x + hat.width);
                // Only a monitor stands on a foot.
                verify(!find("foot", hat).visible);
                verify(find("foot", monitor).visible);
                // None is drawn outside its picture.
                for (const screen of [hat, monitor]) {
                    verify(screen.x >= 0 && screen.y >= 0);
                    verify(screen.x + screen.width <= screen.parent.width && screen.y + screen.height <= screen.parent.height);
                }
            }
            compare(find("screen-" + hatAt, tile("only:DSI-1")).on, true);
            compare(find("screen-" + hatAt, tile("only:HDMI-A-1")).on, false);
        }

        // One above the other, where they stand like that.
        function test_pictures_one_above_the_other() {
            startWithTheHat(3);
            view.display.placeBeside("DSI-1", "below");
            const at = view.display.shapes.findIndex(shape => shape.builtIn);
            tryVerify(() => view.display.shapes[at].y === 1080);
            const hat = find("screen-" + at, tile("extend"));
            const monitor = find("screen-" + (1 - at), tile("extend"));
            tryVerify(() => hat.y >= monitor.y + monitor.height);
            verify(hat.y + hat.height <= hat.parent.height);
            verify(!find("foot", monitor).visible);
        }

        // All in one row or two in each, never one alone in the last.
        function test_rows_of_arrangements_data() {
            return [
                { tag: "HAT lying", width: 640, rows: 1 },
                { tag: "HAT upright", width: 480, rows: 2 },
                { tag: "HAT lying, at 125%", width: 512, rows: 2 },
                { tag: "window with the list beside it", width: 760, rows: 2 },
                { tag: "larger window", width: 960, rows: 1 },
            ];
        }

        function test_rows_of_arrangements(data) {
            startWithTheHat(3);
            view.anchors.fill = undefined;
            view.width = data.width;
            view.height = 448;
            const tiles = ["extend", "duplicate", "only:HDMI-A-1", "only:DSI-1"].map(tile);
            tryVerify(() => new Set(tiles.map(t => t.y)).size === data.rows);
            compare(new Set(tiles.map(t => t.x)).size, 4 / data.rows);
        }

        function test_only_one_and_back() {
            startWithTv();
            view.display.secondsToAnswer = 1;
            mouseClick(tile("only:HDMI-A-2"));
            const alert = find("keepAlert");
            tryCompare(alert, "opened", true);
            compare(mockScreens.state("HDMI-A-1"), "off");
            compare(alert.message, "The screens go back to how they were in 1 second.");
            // Nobody saw it.
            tryCompare(alert, "opened", false, 2500);
            tryVerify(() => tile("extend").checked);
            compare(mockScreens.state("HDMI-A-1"), "1920x1080@60000 at 0,0 scale 1 transform 0");
            compare(mockScreens.saved(), "");
        }

        function test_screens_with_no_size_in_common() {
            startWithScreens(true);
            tryCompare(find("item-arrangement"), "visible", true);
            verify(!tile("duplicate").enabled);
            compare(find("item-arrangement").footer, "Duplicate: These screens have no size in common.");
            mouseClick(tile("duplicate"));
            wait(50);
            compare(mockScreens.applied(), 0);
        }

        function test_arrange_with_the_keyboard() {
            startWithTv();
            // The page starts at the arrangement in use.
            tryVerify(() => tile("extend").activeFocus);
            keyClick(Qt.Key_Right);
            verify(tile("duplicate").activeFocus);
            keyClick(Qt.Key_Tab);
            verify(find("place-HDMI-A-1").activeFocus);
            keyClick(Qt.Key_Tab);
            verify(find("place-HDMI-A-2").activeFocus);
            keyClick(Qt.Key_Left);
            tryVerify(() => mockScreens.state("HDMI-A-1") === "1920x1080@60000 at 3840,0 scale 1 transform 0");
            // It keeps the keyboard, and nothing is asked.
            verify(find("place-HDMI-A-2").activeFocus);
            verify(!find("keepAlert").opened);
            tryVerify(() => mockScreens.saved().includes(" position 3840,0 "));
            tryVerify(() => {
                keyClick(Qt.Key_Down);
                return mockScreens.state("HDMI-A-2") === "3840x2160@30000 at 0,1080 scale 1 transform 0";
            });
        }

        function test_drag_a_screen() {
            startWithTv();
            const monitor = find("place-HDMI-A-1");
            const tv = find("place-HDMI-A-2");
            const picture = find("screenLayout");
            // To size, beside each other, in the middle.
            compare(Math.round(tv.width / monitor.width), 2);
            fuzzyCompare(tv.x, monitor.x + monitor.width, 1);
            fuzzyCompare(monitor.x, picture.width - tv.x - tv.width, 1);
            // The TV, over to the left of the monitor.
            const y = tv.height / 2;
            mousePress(tv, tv.width / 2, y);
            for (let i = 1; i <= 10; ++i)
                mouseMove(tv, tv.width / 2 - (tv.width + monitor.width) / 10, y);
            verify(tv.x < monitor.x);
            compare(mockScreens.applied(), 0);
            mouseRelease(tv, tv.width / 2, y);
            tryVerify(() => mockScreens.state("HDMI-A-2") === "3840x2160@30000 at 0,0 scale 1 transform 0");
            compare(mockScreens.state("HDMI-A-1"), "1920x1080@60000 at 3840,0 scale 1 transform 0");
            tryVerify(() => Math.abs(monitor.x - tv.x - tv.width) < 1);
            compare(mockScreens.applied(), 1);
            // Moved a little: it goes back to its place, and nothing changes.
            const x = tv.x;
            mouseDrag(tv, tv.width / 2, y, 12, 0);
            tryVerify(() => Math.abs(tv.x - x) < 1);
            wait(50);
            compare(mockScreens.applied(), 1);
        }

        function test_the_main_screen() {
            startWithTv();
            const first = find("main-HDMI-A-1");
            const second = find("main-HDMI-A-2");
            compare([first.text, second.text].join(), "DELL U2415,TV");
            verify(first.checked && !second.checked);
            verify(find("mainMark", find("place-HDMI-A-1")).visible);
            mouseClick(second);
            tryVerify(() => second.checked && !first.checked);
            compare(view.display.mainScreen, "HDMI-A-2");
            verify(find("mainMark", find("place-HDMI-A-2")).visible);
            // Nothing on the screens moves for it.
            compare(mockScreens.applied(), 0);
        }

        function test_opened_at_a_setting() {
            plugDell();
            // The screens come after the page: it goes there all the same.
            const page = start("display/rotation");
            tryCompare(page, "highlightedItem", "rotation");
        }

        function test_no_screen_and_no_compositor() {
            root.width = 700; // one column
            start("display");
            tryCompare(view.display, "available", true);
            tryVerify(() => find("noScreen").visible);
            compare(find("noScreens").footer, "");
            compare(find("page-display").value, "");
            mockScreens.stop();
            tryCompare(view.display, "available", false);
            compare(find("noScreens").footer, "The desktop does not let Settings change the screens.");
            // Escape still leaves the page.
            keyClick(Qt.Key_Escape);
            tryCompare(view.navigator, "depth", 1);
        }
    }
}
