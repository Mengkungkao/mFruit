// Settings in a wide window, with the mouse and the keyboard: the list as a
// sidebar and the page beside it, one page taking the place of another,
// search, the keys, a question over the whole window, and the window made
// narrow and wide again.
import QtQuick
import QtTest
import MFruit
import MFruit.Settings

// TestCase draws nothing (it is not visible): the view is beside it.
Item {
    id: root

    width: 980
    height: 640

    Component {
        id: settings

        SettingsView {
            anchors.fill: parent
            focus: true
        }
    }

    TestCase {
        name: "Wide"
        when: windowShown

        property SettingsView view: null

        function find(name) {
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

        function start(path) {
            view = createTemporaryObject(settings, root, { startPath: path });
            verify(view !== null);
            settle();
            // The rows are in their places.
            tryVerify(() => place(find("page-raspberry-pi")).y > place(find("page-wifi")).y);
            tryCompare(view, "animated", true);
        }

        // Where an item is in the view.
        function place(item) {
            const at = item.mapToItem(view, 0, 0);
            return Qt.rect(at.x, at.y, item.width, item.height);
        }

        // How many pages there are, beside the list.
        function pages() {
            let count = 0;
            const look = parent => {
                for (const child of parent.children) {
                    if (child instanceof DetailPage && child.visible)
                        ++count;
                    else
                        look(child);
                }
            };
            look(view);
            return count;
        }

        function init() {
            Theme.reduceMotion = false;
            root.width = 980;
            root.height = 640;
        }

        function cleanup() {
            init();
        }

        // The list on the left, General beside it, and the keyboard in the
        // search field.
        function test_1_side_by_side() {
            start("");
            verify(view.wide);
            compare(place(view.rootPage), Qt.rect(0, 0, 280, 640));
            compare(view.topPage.pageId, "general");
            compare(place(view.topPage), Qt.rect(281, 0, 699, 640));
            compare(view.title, "General");
            verify(find("page-general").current);
            verify(!find("page-sound").current);
            verify(view.rootPage.activeFocus);
            verify(!view.rootPage.searchField.activeFocus);
            compare(findChild(view.topPage, "backButton")?.visible ?? false, false);
            // Who is logged in, over the search field.
            const account = place(find("account"));
            verify(account.x >= 0 && account.right <= 280 && account.y >= 0, account);
            verify(account.bottom < place(view.rootPage.searchField).y, account);
            // Every page of the list is in the sidebar, in sight; those inside
            // General are not.
            for (const id of ["wifi", "bluetooth", "general", "accessibility", "appearance", "desktop-dock", "display", "keyboard", "lock-screen", "notifications", "sound", "raspberry-pi"]) {
                const at = place(find("page-" + id));
                verify(at.x >= 0 && at.right <= 280 && at.bottom <= 640, id + " " + at);
                compare(at.height, 40);
            }
            verify(place(find("page-storage")).x > 281);
        }

        // General is a list of its own: a page of it opens over it, with the
        // way back, and the sidebar keeps saying General.
        function test_2_general_and_the_pages_in_it() {
            start("");
            mouseClick(find("page-general"));
            settle();
            compare(view.title, "General");
            verify(!findChild(view.topPage, "backButton").visible);
            const ids = ["about", "software-update", "storage", "startup-apps", "datetime"];
            for (let i = 0; i < ids.length; ++i) {
                verify(place(find("page-" + ids[i])).x > 281, ids[i]);
                if (i > 0)
                    verify(place(find("page-" + ids[i])).y > place(find("page-" + ids[i - 1])).y);
            }
            const general = view.topPage;
            mouseClick(find("page-datetime"));
            compare(view.navigator.path, ["general", "datetime"]);
            settle();
            compare(view.title, "Date & Time");
            compare(place(view.topPage), Qt.rect(281, 0, 699, 640));
            verify(view.topPage.activeFocus);
            verify(find("page-general").current);
            const back = findChild(view.topPage, "backButton");
            verify(back.visible);
            compare(back.text, "General");
            // The heading is under the bar, not under the page's edge.
            verify(place(findChild(view.topPage, "pageTitle")).y >= 52);
            mouseClick(back);
            settle();
            compare(view.topPage, general);
            compare(view.navigator.path, ["general"]);
            // Back on the row one came from.
            verify(find("page-datetime").activeFocus);
            compare(place(view.topPage).x, 281);
        }

        // A page opened from General as it is at first was chosen: it has the
        // keyboard, and stays when the window becomes narrow.
        function test_2_from_general_at_first() {
            start("");
            mouseClick(find("page-storage"));
            settle();
            compare(view.navigator.path, ["general", "storage"]);
            verify(view.topPage.activeFocus);
            const page = view.topPage;
            root.width = 600;
            settle();
            compare(view.topPage, page);
            compare(findChild(page, "backButton").text, "General");
            mouseClick(findChild(page, "backButton"));
            settle();
            compare(view.topPage.pageId, "general");
        }

        // Found by search, or asked for by a second mfruit-settings.
        function test_2_another_way_from_general_at_first() {
            start("");
            verify(view.navigator.openPath("about/kernel"));
            settle();
            tryCompare(view.topPage, "highlightedItem", "kernel");
            verify(view.topPage.activeFocus);
            keyClick(Qt.Key_Escape);
            verify(find("page-general").activeFocus);
        }

        // Every way back: the keys, the mouse's button, General in the sidebar.
        function test_2_ways_back_to_general_data() {
            return [
                { tag: "Alt+Left", leave: () => keyClick(Qt.Key_Left, Qt.AltModifier) },
                { tag: "Back key", leave: () => keyClick(Qt.Key_Back) },
                { tag: "mouse", leave: () => mouseClick(view, 600, 320, Qt.BackButton) },
                { tag: "sidebar", leave: () => mouseClick(find("page-general")) }
            ];
        }

        function test_2_ways_back_to_general(data) {
            start("general");
            find("page-storage").forceActiveFocus();
            keyClick(Qt.Key_Return);
            settle();
            compare(view.topPage.pageId, "storage");
            data.leave();
            settle();
            compare(view.navigator.path, ["general"]);
            compare(view.topPage.pageId, "general");
            tryVerify(() => pages() === 1);
        }

        // From search or the command line there is no General under it yet.
        function test_2_straight_to_a_page_in_general() {
            start("about/kernel");
            compare(view.navigator.path, ["about/kernel"]);
            verify(find("page-general").current);
            compare(findChild(view.topPage, "backButton").text, "General");
            // Escape goes to the sidebar's row, as from any page.
            keyClick(Qt.Key_Escape);
            verify(find("page-general").activeFocus);
            compare(view.topPage.pageId, "about");
            mouseClick(findChild(view.topPage, "backButton"));
            settle();
            compare(view.navigator.path, ["general"]);
            verify(find("page-about").activeFocus);
        }

        // Down and Up go through General's rows.
        function test_2_the_keyboard_in_general() {
            start("general");
            verify(find("page-about").activeFocus);
            keyClick(Qt.Key_Down);
            verify(find("page-software-update").activeFocus);
            keyClick(Qt.Key_Up);
            keyClick(Qt.Key_Up);
            verify(find("page-about").activeFocus);
        }

        // The heading is small: the settings begin near the top.
        function test_1_a_small_heading() {
            start("appearance");
            const title = find("pageTitle");
            compare(title.text, "Appearance");
            verify(place(title).bottom < 60, place(title).bottom);
            // Inside General there is a bar over it.
            verify(view.navigator.openPath("about"));
            settle();
            verify(place(find("item-name")).y < 160, place(find("item-name")).y);
        }

        // One tap from one page to another: it is there at once, and the
        // other one is gone.
        function test_2_a_tap_shows_another_page() {
            start("");
            mouseClick(find("page-sound"));
            compare(view.navigator.path, ["sound"]);
            compare(view.topPage.pageId, "sound");
            compare(view.topPage.x, 0);
            compare(pages(), 1);
            settle();
            verify(find("page-sound").current);
            verify(!find("page-general").current);
            compare(view.title, "Sound");
            // The keyboard is in the page.
            verify(view.topPage.activeFocus);
            mouseClick(find("page-raspberry-pi"));
            compare(view.navigator.path, ["raspberry-pi"]);
            compare(pages(), 1);
            settle();
            // Tapped again, it stays.
            const page = view.topPage;
            mouseClick(find("page-raspberry-pi"));
            compare(view.topPage, page);
        }

        function test_3_a_page_to_start_with() {
            start("raspberry-pi/ssh");
            compare(view.navigator.path, ["raspberry-pi/ssh"]);
            tryCompare(view.topPage, "highlightedItem", "ssh");
            verify(find("page-raspberry-pi").current);
            verify(view.topPage.activeFocus);
            compare(pages(), 1);
            // Settings started again, at another page.
            verify(view.navigator.openPath("about/kernel"));
            compare(view.topPage.pageId, "about");
            compare(pages(), 1);
        }

        function test_4_the_keyboard() {
            start("");
            keyClick(Qt.Key_Down);
            verify(find("page-wifi").activeFocus);
            keyClick(Qt.Key_Up);
            verify(view.rootPage.searchField.activeFocus);
            // The last row is the last: Down does not go into the page.
            find("page-sound").forceActiveFocus();
            keyClick(Qt.Key_Down);
            verify(find("page-raspberry-pi").activeFocus);
            keyClick(Qt.Key_Down);
            verify(find("page-raspberry-pi").activeFocus);
            compare(view.navigator.currentPage, "general");
            keyClick(Qt.Key_Return);
            compare(view.navigator.currentPage, "raspberry-pi");
            verify(view.topPage.activeFocus);
            // Escape goes back to the row, and the page stays.
            keyClick(Qt.Key_Escape);
            verify(find("page-raspberry-pi").activeFocus);
            compare(view.navigator.path, ["raspberry-pi"]);
            keyClick(Qt.Key_Escape);
            compare(view.navigator.path, ["raspberry-pi"]);
            // Nor do the other ways back leave it.
            keyClick(Qt.Key_Left, Qt.AltModifier);
            mouseClick(view, 600, 320, Qt.BackButton);
            compare(view.navigator.path, ["raspberry-pi"]);
            keyClick(Qt.Key_F, Qt.ControlModifier);
            verify(view.rootPage.searchField.activeFocus);
            compare(view.navigator.path, ["raspberry-pi"]);
        }

        function test_5_search() {
            start("sound");
            keyClick(Qt.Key_F, Qt.ControlModifier);
            type("i2c");
            const result = find("result-raspberry-pi/i2c");
            verify(place(result).right <= 280);
            compare(result.subtitle, "Raspberry Pi");
            compare(findChild(view, "page-wifi"), null);
            // The page stays until something is chosen.
            compare(view.navigator.path, ["sound"]);
            keyClick(Qt.Key_Return);
            compare(view.navigator.path, ["raspberry-pi/i2c"]);
            tryCompare(view.topPage, "highlightedItem", "i2c");
            compare(view.rootPage.searchText, "i2c");
            view.rootPage.focusSearch();
            keyClick(Qt.Key_Escape);
            compare(view.rootPage.searchText, "");
            verify(find("page-raspberry-pi").current);
            type("zebra");
            verify(find("noResults").visible);
            verify(place(find("noResults")).right <= 280);
        }

        // Narrow, the page is over the list, with a way back; it is the same
        // one, where it was.
        function test_6_the_window_becomes_narrow_and_wide() {
            root.height = 360;
            start("raspberry-pi");
            const page = view.topPage;
            verify(page.flickable.contentHeight > 400);
            page.flickable.contentY = 30;
            tryCompare(page.flickable, "contentY", 30);
            root.width = 600;
            verify(!view.wide);
            compare(view.topPage, page);
            compare(place(page), Qt.rect(0, 0, 600, 360));
            tryCompare(page.flickable, "contentY", 30);
            verify(findChild(page, "backButton").visible);
            settle();
            root.width = 980;
            compare(view.topPage, page);
            compare(place(page), Qt.rect(281, 0, 699, 360));
            compare(place(view.rootPage), Qt.rect(0, 0, 280, 360));
            verify(!findChild(page, "backButton").visible);
            root.width = 600;
            mouseClick(findChild(page, "backButton"));
            settle();
            compare(view.topPage, view.rootPage);
            compare(place(view.rootPage), Qt.rect(0, 0, 600, 360));
            verify(find("page-raspberry-pi").activeFocus);
            // Wide again: there is a page.
            root.width = 980;
            compare(view.topPage.pageId, "general");
            compare(pages(), 1);
        }

        // General and the page over it, both where they were: back goes to
        // General, and from there to the list.
        function test_6_narrow_in_general() {
            start("general");
            mouseClick(find("page-about"));
            settle();
            root.width = 600;
            settle();
            const back = findChild(view.topPage, "backButton");
            compare(back.text, "General");
            mouseClick(back);
            settle();
            compare(view.topPage.pageId, "general");
            const list = findChild(view.topPage, "backButton");
            compare(list.text, "Settings");
            root.width = 980;
            verify(!list.visible);
            root.width = 600;
            mouseClick(list);
            settle();
            compare(view.topPage, view.rootPage);
            verify(find("page-general").activeFocus);
        }

        // Narrow, a page nobody chose makes way for the list.
        function test_6_narrow_before_a_page_was_chosen() {
            start("");
            root.width = 600;
            settle();
            compare(view.topPage, view.rootPage);
            compare(view.navigator.depth, 1);
            compare(pages(), 0);
            // Not in the field, which would open the on-screen keyboard;
            // typing goes there all the same.
            verify(!view.rootPage.searchField.activeFocus);
            keyClick(Qt.Key_S);
            verify(view.rootPage.searchField.activeFocus);
            compare(view.rootPage.searchText, "s");
        }

        // While a page slides out in one column.
        function test_6_wide_while_a_page_slides_out() {
            root.width = 600;
            start("about");
            view.navigator.back();
            wait(60);
            verify(!view.settled);
            root.width = 980;
            settle();
            compare(view.topPage.pageId, "general");
            tryVerify(() => pages() === 1);
            compare(place(view.rootPage), Qt.rect(0, 0, 280, 640));
        }

        // A little wider than one column: the sidebar is narrower.
        function test_7_the_smallest_wide_window() {
            root.width = 719;
            start("about");
            verify(!view.wide);
            root.width = 720;
            verify(view.wide);
            compare(place(view.rootPage), Qt.rect(0, 0, 216, 640));
            compare(place(view.topPage), Qt.rect(217, 0, 503, 640));
            const name = findChild(find("page-raspberry-pi"), "name");
            verify(!name.truncated, name.width);
        }

        // A question covers the sidebar too, which takes no taps then.
        function test_8_a_question_covers_the_window() {
            start("raspberry-pi");
            const alert = view.topPage.restartAlert;
            alert.open();
            tryCompare(alert, "opened", true);
            compare(place(alert), Qt.rect(0, 0, 980, 640));
            mouseClick(view, 100, 200);
            compare(view.navigator.path, ["raspberry-pi"]);
            // Nor does Ctrl+F take the keyboard behind it.
            keyClick(Qt.Key_F, Qt.ControlModifier);
            verify(!view.rootPage.searchField.activeFocus);
            verify(alert.opened);
            root.width = 600;
            compare(place(alert), Qt.rect(0, 0, 600, 640));
            verify(alert.opened);
            keyClick(Qt.Key_Escape);
            verify(!alert.opened);
            compare(view.navigator.path, ["raspberry-pi"]);
        }

        function test_9_reduce_motion() {
            Theme.reduceMotion = true;
            start("");
            mouseClick(find("page-display"));
            compare(view.topPage.x, 0);
            compare(pages(), 1);
            settle();
            compare(view.topPage.opacity, 1);
        }
    }
}
