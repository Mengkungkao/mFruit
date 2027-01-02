// The Startup Apps page with the mouse and the keyboard, against files and
// apps of the tests' own (mockLook of tst_qml.cpp).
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
        name: "StartupApps"
        when: windowShown

        property SettingsView view: null

        function find(name, parent) {
            const found = findChild(parent ?? view, name);
            verify(found !== null, "no " + name);
            return found;
        }

        function start(path) {
            view = createTemporaryObject(settings, root, { startPath: path ?? "startup-apps" });
            verify(view !== null);
            tryCompare(view, "settled", true);
            waitForPolish(root.Window.window);
            return view.topPage;
        }

        function ids(page) {
            return page.startup.list.map(app => app.id);
        }

        function initTestCase() {
            mockLook.installApp("pen.desktop", "Pen");
            mockLook.installApp("zebra.desktop", "Zebra");
        }

        function init() {
            Theme.reduceMotion = true;
            mockLook.reset();
        }

        function cleanup() {
            Theme.reduceMotion = false;
            mockLook.reset();
        }

        function test_empty() {
            const page = start();
            verify(find("noApps").visible);
            verify(find("item-add-app").activeFocus);
        }

        function test_add_with_the_mouse() {
            const page = start();
            mouseClick(find("item-add-app"));
            tryCompare(page.addSheet, "opened", true);
            waitForPolish(root.Window.window);
            verify(!find("appSearch").activeFocus);
            tryVerify(() => findChild(page.addSheet, "add-pen.desktop") !== null);
            // Once it has come up.
            const row = find("add-pen.desktop", page.addSheet);
            tryVerify(() => row.mapToItem(root, 0, row.height).y < root.height);
            mouseClick(row);
            tryCompare(page.addSheet, "opened", false);
            compare(ids(page), ["pen.desktop"]);
            waitForPolish(root.Window.window);
            compare(find("app-pen.desktop").subtitle, "");
            verify(find("app-pen.desktop").activeFocus);
            compare(find("switch-pen.desktop").checked, true);
            verify(mockLook.startupFile("pen.desktop").includes("X-mFruit-Added=true"));
        }

        function test_add_with_the_keyboard() {
            const page = start();
            keyClick(Qt.Key_Return);
            tryCompare(page.addSheet, "opened", true);
            // Typing searches.
            keyClick("z");
            keyClick("e");
            compare(find("appSearch").text, "ze");
            tryCompare(find("appList"), "count", 1);
            keyClick("q");
            tryCompare(find("appList"), "count", 0);
            verify(find("nothingFound").visible);
            keyClick(Qt.Key_Backspace);
            keyClick(Qt.Key_Return);
            tryCompare(page.addSheet, "opened", false);
            compare(ids(page), ["zebra.desktop"]);
            // It cannot be added again.
            page.openAdd();
            compare(page.startup.matching("zebra"), []);
            tryCompare(page.addSheet, "opened", true);
            keyClick(Qt.Key_Escape);
            tryCompare(page.addSheet, "opened", false);
            verify(find("item-add-app").activeFocus);
        }

        function test_off_and_on() {
            mockLook.addStartupApp("chat.desktop", "Chat");
            const page = start();
            compare(find("app-chat.desktop").subtitle, "Added by the app");
            verify(find("app-chat.desktop").iconSource.toString().includes("photo.png"));
            mouseClick(find("switch-chat.desktop"));
            tryVerify(() => !page.startup.list[0].on);
            verify(!page.removeAlert.opened);
            verify(mockLook.startupFile("chat.desktop").includes("Hidden=true"));
            // The row is there, and the keyboard is on its switch.
            compare(find("switch-chat.desktop").checked, false);
            tryCompare(find("switch-chat.desktop"), "activeFocus", true);
            keyClick(Qt.Key_Space);
            tryVerify(() => page.startup.list[0].on);
            verify(!mockLook.startupFile("chat.desktop").includes("Hidden"));
        }

        function test_remove() {
            mockLook.addStartupApp("chat.desktop", "Chat");
            const page = start();
            mouseClick(find("app-chat.desktop"), 60);
            tryCompare(page.removeAlert, "opened", true);
            verify(page.removeAlert.title.includes("Chat"));
            keyClick(Qt.Key_Escape);
            tryCompare(page.removeAlert, "opened", false);
            compare(ids(page), ["chat.desktop"]);
            tryCompare(find("app-chat.desktop"), "activeFocus", true);
            keyClick(Qt.Key_Return);
            tryCompare(page.removeAlert, "opened", true);
            keyClick(Qt.Key_Tab);
            keyClick(Qt.Key_Tab);
            keyClick(Qt.Key_Return);
            tryCompare(page.removeAlert, "opened", false);
            compare(ids(page), []);
            verify(find("noApps").visible);
            verify(find("item-add-app").activeFocus);
        }

        function test_one_that_appears() {
            const page = start();
            // The folder is there once an app was added.
            verify(page.startup.add("pen.desktop"));
            mockLook.addStartupApp("chat.desktop", "Chat");
            tryVerify(() => ids(page).length === 2);
            compare(ids(page), ["chat.desktop", "pen.desktop"]);
            // The keyboard stays on the switch it was on, whose row is new.
            find("switch-pen.desktop").forceActiveFocus();
            mockLook.addStartupApp("dog.desktop", "Dog");
            tryVerify(() => ids(page).length === 3);
            tryVerify(() => find("switch-pen.desktop").activeFocus);
        }

        function test_what_cannot_be_written() {
            const page = start();
            verify(!page.startup.add("nothing.desktop"));
            tryCompare(page.messageAlert, "opened", true);
            keyClick(Qt.Key_Return);
            tryCompare(page.messageAlert, "opened", false);
        }

        function test_from_search_and_general() {
            start("startup-apps/add-app");
            tryCompare(view.topPage, "highlightedItem", "add-app");
            compare(view.navigator.currentPage, "startup-apps");
            // Back is General, which has it among its rows.
            view.navigator.back();
            tryCompare(view, "settled", true);
            compare(view.navigator.currentPage, "general");
            tryVerify(() => find("page-startup-apps").activeFocus);
        }

        function test_no_binding_loops_or_overlap() {
            mockLook.addStartupApp("chat.desktop", "A Chat With a Very Long Name That Does Not Fit Beside the Switch on a Small Screen");
            root.width = 360;
            start();
            const row = find("app-chat.desktop");
            const toggle = find("switch-chat.desktop");
            verify(toggle.x >= row.width - row.rightPadding);
            verify(toggle.x + toggle.width <= row.width);
            root.width = 760;
        }
    }
}
