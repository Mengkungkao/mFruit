// The Lock Screen page with the mouse and the keyboard, against GNOME's
// settings in memory (mockLook of tst_qml.cpp): when the screen turns off,
// as chosen here and by another program.
import QtQuick
import QtTest
import MFruit
import MFruit.Settings

Item {
    id: root

    width: 760
    height: 800

    Component {
        id: settings

        SettingsView {
            anchors.fill: parent
            focus: true
        }
    }

    RestChoices {
        id: choices
    }
    LockChoices {
        id: locks
    }

    TestCase {
        name: "LockScreen"
        when: windowShown

        property SettingsView view: null

        function find(name) {
            const found = findChild(view, name);
            verify(found !== null, "no " + name);
            return found;
        }

        function start(path) {
            view = createTemporaryObject(settings, root, { startPath: path });
            verify(view !== null);
            tryCompare(view, "settled", true);
            waitForPolish(root.Window.window);
            return view.topPage;
        }

        function texts() {
            return find("timeSheet").choices.map(choice => choice.text + (choice.current ? "*" : ""));
        }

        function init() {
            choices.seconds = 600;
            mockAccount.setPassword(true);
            locks.refresh();
            locks.seconds = 300;
        }

        function test_choose() {
            start("lock-screen");
            const row = find("item-screen-off");
            compare(row.value, "10 minutes");
            verify(row.activeFocus);
            mouseClick(row);
            const sheet = find("timeSheet");
            tryCompare(sheet, "opened", true);
            compare(texts(), ["1 minute", "2 minutes", "5 minutes", "10 minutes*", "30 minutes", "1 hour", "Never"]);
            // The keyboard is at the one in use.
            keyClick(Qt.Key_Up);
            keyClick(Qt.Key_Return);
            compare(choices.seconds, 300);
            compare(row.value, "5 minutes");
            tryCompare(sheet, "opened", false);
            verify(row.activeFocus);
            keyClick(Qt.Key_Return);
            tryCompare(sheet, "opened", true);
            for (let i = 0; i < 4; i++)
                keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Return);
            compare(choices.seconds, 0);
            compare(row.value, "Never");
        }

        function test_left_as_it_is() {
            start("lock-screen");
            const row = find("item-screen-off");
            keyClick(Qt.Key_Return);
            tryCompare(find("timeSheet"), "opened", true);
            keyClick(Qt.Key_Escape);
            tryCompare(find("timeSheet"), "opened", false);
            compare(choices.seconds, 600);
            verify(row.activeFocus);
        }

        // One that is not among them is, while it is in use.
        function test_another_programs_time() {
            start("lock-screen");
            choices.seconds = 900;
            tryCompare(find("item-screen-off"), "value", "15 minutes");
            keyClick(Qt.Key_Return);
            tryCompare(find("timeSheet"), "opened", true);
            compare(texts(), ["1 minute", "2 minutes", "5 minutes", "10 minutes", "15 minutes*", "30 minutes", "1 hour",
                              "Never"]);
            keyClick(Qt.Key_Escape);
            choices.seconds = 45;
            tryCompare(find("item-screen-off"), "value", "45 seconds");
        }

        function test_ask_for_the_password() {
            start("lock-screen/ask-password");
            const row = find("item-ask-password");
            compare(row.value, "After 5 minutes");
            compare(find("item-lock-now").value, "Super and L");
            mouseClick(row);
            const sheet = find("delaySheet");
            tryCompare(sheet, "opened", true);
            compare(sheet.choices.map(choice => choice.text + (choice.current ? "*" : "")),
                    ["At Once", "After 1 minute", "After 5 minutes*", "After 15 minutes", "Never"]);
            keyClick(Qt.Key_Up);
            keyClick(Qt.Key_Up);
            keyClick(Qt.Key_Return);
            tryCompare(sheet, "opened", false);
            compare(locks.seconds, 0);
            compare(row.value, "At Once");
            verify(row.activeFocus);
            keyClick(Qt.Key_Return);
            tryCompare(sheet, "opened", true);
            for (let i = 0; i < 4; i++)
                keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Return);
            compare(locks.seconds, -1);
            compare(row.value, "Never");
        }

        // Nobody could unlock it.
        function test_without_a_password() {
            mockAccount.setPassword(false);
            start("lock-screen");
            const row = find("item-ask-password");
            verify(!row.enabled);
            compare(row.value, "Never");
            mouseClick(row);
            verify(!find("delaySheet").opened);
        }

        function test_found_by_search() {
            const page = start("lock-screen/screen-off");
            compare(page.pageId, "lock-screen");
            view.rootPage.searchText = "blank";
            tryCompare(view.search, "count", 1);
        }
    }
}
