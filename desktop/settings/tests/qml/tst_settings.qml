// Settings with the mouse, the keyboard and a finger: the list, a page
// sliding in and out, search, and the keys.
import QtQuick
import QtTest
import MFruit
import MFruit.Settings

// TestCase draws nothing (it is not visible): the view is beside it.
Item {
    id: root

    width: 700
    // The whole list fits.
    height: 750

    SettingsView {
        id: view

        anchors.fill: parent
        focus: true
    }

    Component {
        id: startAt

        SettingsView {
            width: 600
            height: 500
        }
    }

    TestCase {
        name: "Settings"
        when: windowShown

        function row(name) {
            const found = findChild(view, name);
            verify(found !== null, "no " + name);
            return found;
        }

        function settle() {
            tryCompare(view, "settled", true);
        }

        function type(text) {
            for (const c of text)
                keyClick(c);
        }

        function init() {
            Theme.reduceMotion = false;
            view.navigator.home();
            settle();
            view.rootPage.searchText = "";
            view.rootPage.lastRow = null;
            view.rootPage.flickable.contentY = 0;
            view.rootPage.searchField.forceActiveFocus();
        }

        function test_1_the_list() {
            compare(view.title, "Settings");
            compare(view.navigator.depth, 1);
            compare(view.catalog.sections.length, 3);
            for (const id of ["wifi", "bluetooth", "general", "accessibility", "appearance", "desktop-dock", "display", "keyboard", "lock-screen", "notifications", "sound", "raspberry-pi"])
                verify(row("page-" + id).visible, id);
            compare(row("page-raspberry-pi").text, "Raspberry Pi");
        }

        // Who is logged in stands over the search field, in the place of a
        // large title, which the window's own bar has already.
        function test_1_the_account_over_the_search() {
            const account = row("account");
            verify(Person.realName !== "");
            compare(account.realName, Person.realName);
            compare(account.initials, Person.initials);
            compare(findChild(account, "accountName").text, Person.realName);
            const at = account.mapToItem(view, 0, 0);
            const field = view.rootPage.searchField.mapToItem(view, 0, 0);
            verify(at.y > 0 && at.y < 24, at.y);
            verify(at.y + account.height < field.y);
            verify(field.y < 120, field.y);
            compare(findChild(view.rootPage, "backButton"), null);
        }

        // It opens the page about them, which is not in the list.
        function test_1_the_account_opens_its_page() {
            const account = row("account");
            compare(findChild(view.rootPage, "page-users"), null);
            mouseClick(account);
            tryCompare(view, "settled", true);
            compare(view.navigator.path, ["users"]);
            compare(view.title, "Users");
            keyClick(Qt.Key_Escape);
            tryCompare(view, "settled", true);
            compare(view.navigator.depth, 1);
            verify(account.activeFocus);
            keyClick(Qt.Key_Down);
            verify(view.rootPage.searchField.activeFocus);
            keyClick(Qt.Key_Up);
            verify(account.activeFocus);
        }

        // A name of any length keeps to its place.
        function test_1_a_long_name() {
            const account = row("account");
            account.realName = "Wilhelmina Featherstonehaugh-Cholmondeley of Saint Leonards-on-Sea and Hastings";
            const name = findChild(account, "accountName");
            tryCompare(name, "truncated", true);
            verify(name.mapToItem(account, name.width, 0).x <= account.width);
            account.realName = Qt.binding(() => Person.realName);
        }

        // No text field has the keyboard when Settings opens: on a touch
        // screen that alone would bring up the on-screen keyboard.
        function test_1_opens_without_a_text_field() {
            const other = createTemporaryObject(startAt, root, { focus: true });
            other.forceActiveFocus();
            verify(other.rootPage.activeFocus);
            verify(!other.rootPage.searchField.activeFocus);
            // Down goes to the search field's first row all the same.
            keyClick(Qt.Key_Down);
            verify(findChild(other, "page-wifi").activeFocus);
            // And typing searches, from a row too.
            type("i2");
            verify(other.rootPage.searchField.activeFocus);
            compare(other.rootPage.searchText, "i2");
            keyClick(Qt.Key_Down);
            type("c");
            compare(other.rootPage.searchText, "i2c");
        }

        // Not what is no text: a shortcut, or a key that does something.
        function test_1_keys_that_are_no_text() {
            const other = createTemporaryObject(startAt, root, { focus: true });
            other.forceActiveFocus();
            keyClick(Qt.Key_X, Qt.ControlModifier);
            keyClick(Qt.Key_Backspace);
            keyClick(Qt.Key_Escape);
            keyClick(Qt.Key_Delete);
            verify(!other.rootPage.searchField.activeFocus);
            compare(other.rootPage.searchText, "");
        }

        function test_2_a_tap_slides_a_page_in_and_back_out() {
            const wifi = row("page-wifi");
            mouseClick(wifi);
            compare(view.navigator.depth, 2);
            compare(view.navigator.currentPage, "wifi");
            // On its way in from the right.
            verify(view.topPage.x > 0, view.topPage.x);
            settle();
            compare(view.topPage.x, 0);
            // The list moved a third of the way left, under it.
            fuzzyCompare(view.rootPage.x, -0.3 * view.width, 1);
            compare(view.title, "Wi-Fi");
            compare(findChild(view.topPage, "pageTitle").text, "Wi-Fi");
            verify(findChild(view.topPage, "item-country") !== null);

            const page = view.topPage;
            const back = findChild(page, "backButton");
            verify(back.visible);
            compare(back.text, "Settings");
            mouseClick(back);
            compare(view.navigator.depth, 1);
            compare(view.topPage, view.rootPage);
            settle();
            compare(view.rootPage.x, 0);
            // The page is gone, and the keyboard is back on its row.
            tryVerify(() => findChild(view, "pageTitle") === null);
            verify(wifi.activeFocus);
        }

        // A page of General slides in over it, and back is to General.
        function test_2_a_page_in_general() {
            mouseClick(row("page-general"));
            settle();
            const general = view.topPage;
            mouseClick(row("page-storage"));
            compare(view.navigator.path, ["general", "storage"]);
            verify(view.topPage.x > 0, view.topPage.x);
            settle();
            compare(view.title, "Storage");
            const back = findChild(view.topPage, "backButton");
            compare(back.text, "General");
            mouseClick(back);
            settle();
            compare(view.topPage, general);
            verify(row("page-storage").activeFocus);
            keyClick(Qt.Key_Escape);
            settle();
            compare(view.navigator.depth, 1);
            verify(row("page-general").activeFocus);
        }

        // From search, back is to what was found.
        function test_3_search_opens_a_page_in_general() {
            type("storage");
            const result = row("result-storage");
            compare(result.subtitle, "General");
            mouseClick(result);
            settle();
            compare(view.navigator.path, ["storage"]);
            compare(findChild(view.topPage, "backButton").text, "Settings");
            keyClick(Qt.Key_Escape);
            settle();
            verify(row("result-storage").activeFocus);
        }

        // Opened by the command line, back is to the list, at its row.
        function test_10_back_from_a_start_page_in_general() {
            view.navigator.openPath("software-update");
            settle();
            view.navigator.back();
            settle();
            verify(row("page-general").activeFocus);
        }

        // The window made wider, or narrower, while a page slides out: it goes
        // all the same. It stayed, over the list.
        function test_2_a_page_slides_out_of_a_window_that_changes_data() {
            return [{ tag: "wider", width: 716 }, { tag: "narrower", width: 500 }];
        }

        function test_2_a_page_slides_out_of_a_window_that_changes(data) {
            mouseClick(row("page-raspberry-pi"));
            settle();
            view.navigator.back();
            wait(60);
            verify(!view.settled);
            root.width = data.width;
            settle();
            tryVerify(() => findChild(view, "pageTitle") === null);
            compare(view.rootPage.x, 0);
            compare(view.rootPage.width, data.width);
        }

        function cleanup() {
            root.width = 700;
        }

        function test_3_search_and_enter_open_a_setting() {
            type("i2c");
            compare(view.search.query, "i2c");
            // The list gives way to what was found.
            compare(findChild(view, "page-wifi"), null);
            const result = row("result-raspberry-pi/i2c");
            verify(result.visible);
            compare(result.subtitle, "Raspberry Pi");
            keyClick(Qt.Key_Return);
            compare(view.navigator.currentPage, "raspberry-pi");
            compare(view.navigator.currentItem, "i2c");
            settle();
            // Lit up on the page.
            tryCompare(view.topPage, "highlightedItem", "i2c");
            // Escape goes back to what was found, and then clears it.
            keyClick(Qt.Key_Escape);
            compare(view.navigator.depth, 1);
            settle();
            compare(view.rootPage.searchText, "i2c");
            view.rootPage.searchField.forceActiveFocus();
            keyClick(Qt.Key_Escape);
            compare(view.rootPage.searchText, "");
            verify(!view.search.active);
            verify(row("page-wifi").visible);
        }

        function test_4_arrows_choose() {
            type("time");
            verify(view.search.count >= 3, view.search.count);
            keyClick(Qt.Key_Down);
            const first = row("result-datetime/timezone");
            verify(first.activeFocus);
            keyClick(Qt.Key_Down);
            verify(row("result-datetime").activeFocus);
            keyClick(Qt.Key_Up);
            keyClick(Qt.Key_Up);
            verify(view.rootPage.searchField.activeFocus);
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Return);
            compare(view.navigator.currentPage, "datetime");
            compare(view.navigator.currentItem, "");
            settle();
            // Alt+Left goes back too.
            keyClick(Qt.Key_Left, Qt.AltModifier);
            compare(view.navigator.depth, 1);
            settle();
            verify(row("result-datetime").activeFocus);
        }

        function test_5_nothing_found() {
            type("zebra");
            compare(view.search.count, 0);
            verify(row("noResults").visible);
            verify(!row("results").visible);
            keyClick(Qt.Key_Return);
            compare(view.navigator.depth, 1);
        }

        function test_6_ctrl_f_goes_back_to_search() {
            mouseClick(row("page-raspberry-pi"));
            settle();
            keyClick(Qt.Key_F, Qt.ControlModifier);
            compare(view.navigator.depth, 1);
            verify(view.rootPage.searchField.activeFocus);
        }

        function test_7_the_mouse_back_button() {
            mouseClick(row("page-sound"));
            settle();
            mouseClick(view, view.width / 2, view.height / 2, Qt.BackButton);
            compare(view.navigator.depth, 1);
        }

        function test_8_back_at_once_data() {
            return [{ tag: "slides", reduce: false }, { tag: "fades", reduce: true }];
        }

        // Before the page has moved at all, as on a computer that is busy: it
        // does not stay on top of the others, unseen.
        function test_8_back_at_once(data) {
            Theme.reduceMotion = data.reduce;
            view.navigator.openPath("about");
            settle();
            view.navigator.back();
            settle();
            view.navigator.openPath("about");
            view.navigator.back();
            compare(view.topPage, view.rootPage);
            settle();
            compare(view.rootPage.above, null);
            compare(view.rootPage.x, 0);
            // At once: a tap that waited its turn goes to the list, though the
            // page is deleted only a moment later.
            mouseClick(row("page-display"));
            tryVerify(() => view.topPage !== view.rootPage);
            compare(view.topPage.pageId, "display");
        }

        function test_8_reduce_motion_fades() {
            Theme.reduceMotion = true;
            mouseClick(row("page-display"));
            // No sliding: the page is there at once, and fades in.
            compare(view.topPage.x, 0);
            verify(view.topPage.opacity < 1, view.topPage.opacity);
            settle();
            keyClick(Qt.Key_Escape);
            compare(view.navigator.depth, 1);
            // The list is back where it was at once, the page fading over it.
            compare(view.rootPage.x, 0);
            settle();
            tryVerify(() => findChild(view, "pageTitle") === null);
        }

        function test_9_a_swipe_from_the_left_edge_goes_back() {
            mouseClick(row("page-bluetooth"));
            settle();
            const page = view.topPage;
            // In the view's coordinates, which stay put while the page moves.
            // Qt Quick takes touch moves once a frame: a wait after each.
            const touch = touchEvent(view);
            touch.press(0, view, 4, 300).commit();
            for (let x = 40; x <= 400; x += 40) {
                touch.move(0, view, x, 300).commit();
                wait(20);
            }
            // The page follows the finger, and the list under it.
            tryVerify(() => Math.abs(page.slide - 396) < 2, 1000, "slide " + page.slide);
            fuzzyCompare(view.rootPage.x, -0.3 * (view.width - page.slide), 2);
            touch.release(0, view, 400, 300).commit();
            wait(20);
            compare(view.navigator.depth, 1);
            settle();

            // A short, slow swipe springs back.
            mouseClick(row("page-bluetooth"));
            settle();
            const again = view.topPage;
            const brief = touchEvent(view);
            brief.press(0, view, 4, 300).commit();
            for (let x = 10; x <= 100; x += 3) {
                brief.move(0, view, x, 300).commit();
                wait(20);
            }
            brief.release(0, view, 100, 300).commit();
            wait(20);
            compare(view.navigator.depth, 2);
            settle();
            compare(again.x, 0);
        }

        function test_10_a_start_page() {
            const other = createTemporaryObject(startAt, root, { startPath: "about/kernel" });
            verify(other !== null);
            compare(other.navigator.depth, 2);
            compare(other.navigator.currentPage, "about");
            // There at once, not sliding in.
            compare(other.topPage.x, 0);
            compare(other.title, "About");
            tryCompare(other.topPage, "highlightedItem", "kernel");
        }

        function test_11_opening_the_page_on_top_lights_up_another_setting() {
            mouseClick(row("page-raspberry-pi"));
            settle();
            const page = view.topPage;
            view.navigator.open("raspberry-pi", "ssh");
            compare(view.topPage, page);
            tryCompare(page, "highlightedItem", "ssh");
        }
    }
}
