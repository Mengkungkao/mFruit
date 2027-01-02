// The Default Apps page with the mouse and the keyboard, against apps and
// lists of the tests' own (mockLook of tst_qml.cpp).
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
        name: "DefaultApps"
        when: windowShown

        property SettingsView view: null

        function find(name, parent) {
            const found = findChild(parent ?? view, name);
            verify(found !== null, "no " + name);
            return found;
        }

        function start(path) {
            view = createTemporaryObject(settings, root, { startPath: path ?? "default-apps" });
            verify(view !== null);
            tryCompare(view, "settled", true);
            waitForPolish(root.Window.window);
            return view.topPage;
        }

        function offered(page) {
            return page.choiceSheet.choices.map(choice => (choice.current ? "*" : "") + choice.text);
        }

        function init() {
            Theme.reduceMotion = true;
            mockLook.reset();
        }

        function cleanup() {
            Theme.reduceMotion = false;
            mockLook.reset();
        }

        function test_what_opens_what() {
            start();
            const values = {};
            for (const kind of ["browser", "email", "pictures", "pdf", "music", "videos", "text", "folders"])
                values[kind] = find("item-" + kind).value;
            compare(JSON.stringify(values), JSON.stringify({
                browser: "Web", email: "No App", pictures: "Web", pdf: "No App", music: "No App", videos: "No App",
                text: "No App", folders: "Files"
            }));
        }

        function test_choose_with_the_mouse() {
            const page = start();
            mouseClick(find("item-browser"));
            tryCompare(page.choiceSheet, "opened", true);
            compare(offered(page).join(), "Surf,*Web,Find an App in mFruit Store");
            waitForPolish(root.Window.window);
            const row = find("choiceList", page.choiceSheet).itemAtIndex(0);
            tryVerify(() => row.mapToItem(root, 0, row.height).y < root.height);
            mouseClick(row);
            tryCompare(page.choiceSheet, "opened", false);
            compare(find("item-browser").value, "Surf");
            compare(mockLook.opens("x-scheme-handler/https"), "surf.desktop");
            compare(find("item-pictures").value, "Web");
            verify(find("item-browser").activeFocus);
        }

        function test_choose_with_the_keyboard() {
            const page = start();
            verify(find("item-browser").activeFocus);
            keyClick(Qt.Key_Return);
            tryCompare(page.choiceSheet, "opened", true);
            // It begins at the one in use.
            keyClick(Qt.Key_Up);
            keyClick(Qt.Key_Return);
            tryCompare(find("item-browser"), "value", "Surf");
            keyClick(Qt.Key_Return);
            tryCompare(page.choiceSheet, "opened", true);
            keyClick(Qt.Key_Escape);
            tryCompare(page.choiceSheet, "opened", false);
            compare(find("item-browser").value, "Surf");
            verify(find("item-browser").activeFocus);
        }

        function test_no_app_offers_the_store() {
            if (mockDisks === null)
                skip("needs dbus-daemon and python3-dbusmock");
            mockDisks.reset();
            const page = start("default-apps/music");
            mouseClick(find("item-music"));
            tryCompare(page.choiceSheet, "opened", true);
            compare(offered(page).join(), "Find an App in mFruit Store");
            keyClick(Qt.Key_Return);
            tryCompare(page.choiceSheet, "opened", false);
            tryVerify(() => mockDisks.calls().length === 1);
            compare(mockDisks.calls()[0], "Launch org.mfruitos.Store.desktop ");
            // One that does not start: that is said.
            mockDisks.fail("LaunchUris", "org.mfruitos.Core1.Error.NoSuchApp");
            ignoreWarning(/could not open org.mfruitos.Store.desktop/);
            keyClick(Qt.Key_Return);
            tryCompare(page.choiceSheet, "opened", true);
            keyClick(Qt.Key_Return);
            tryCompare(page.messageAlert, "opened", true);
            keyClick(Qt.Key_Return);
            tryCompare(page.messageAlert, "opened", false);
            compare(find("item-music").value, "No App");
        }
    }
}
