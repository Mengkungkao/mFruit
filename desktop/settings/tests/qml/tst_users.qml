// The Users page: a person's own name, picture and password, and the others,
// against stand-ins for mfruitos-system, AccountsService and passwd
// (mockPeople).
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
        name: "Users"
        when: windowShown

        property SettingsView view: null

        function find(name) {
            const found = findChild(view, name);
            verify(found !== null, "no " + name);
            return found;
        }

        function start(path) {
            if (!mockPeople)
                skip("needs dbus-daemon and python3-dbusmock");
            mockPeople.reset();
            Person.refresh();
            view = createTemporaryObject(settings, root, { startPath: path ?? "users" });
            tryCompare(view, "settled", true);
            tryCompare(view.topPage.users, "known", true);
            waitForPolish(root.Window.window);
            return view.topPage;
        }

        function show(row) {
            // The page scrolls to what has the keyboard, once it has it.
            tryVerify(() => view.topPage.lastSetting !== null);
            wait(0);
            view.topPage.reveal(row);
            waitForPolish(root.Window.window);
            tryVerify(() => row.mapToItem(view, 0, row.height).y <= view.height, 2000, "scrolled to " + view.topPage.flickable.contentY);
            mouseClick(row);
        }

        function type(text) {
            for (const letter of text)
                keyClick(letter);
        }

        // Taps a person and then what to do about them.
        function choose(login, index) {
            show(find("user-" + login));
            const sheet = find("personSheet");
            tryCompare(sheet, "opened", true);
            for (let i = 0; i <= index; ++i)
                keyClick(Qt.Key_Down);
            find("choiceList");
            const list = findChild(sheet, "choiceList");
            list.currentIndex = index;
            keyClick(Qt.Key_Return);
            tryCompare(sheet, "opened", false);
        }

        function test_who_there_is() {
            start();
            compare(find("ownName").text, "Ann Lee");
            compare(find("ownAvatar").initials, "AL");
            // White letters on a circle in the accent's colours.
            const avatar = find("ownAvatar");
            tryVerify(() => {
                const at = avatar.mapToItem(root, avatar.width * 0.1, avatar.height / 2);
                const side = grabImage(root).pixel(Math.round(at.x), Math.round(at.y));
                return side.r > side.b + 0.3;
            });
            verify(!find("pictureOff").visible);
            const bob = find("user-bob");
            compare([bob.text, bob.value, bob.subtitle], ["Bob", "Standard", ""]);
            const cleo = find("user-cleo");
            compare([cleo.text, cleo.value, cleo.subtitle], ["Cleo", "Administrator", "Logged in"]);
        }

        function test_my_name() {
            start();
            show(find("item-name"));
            const sheet = find("nameSheet");
            tryCompare(sheet, "opened", true);
            const field = findChild(sheet, "nameField");
            compare(field.text, "Ann Lee");
            type("a,b");
            verify(!sheet.doneEnabled);
            field.selectAll();
            type("Ann Bee");
            keyClick(Qt.Key_Return);
            tryCompare(find("ownName"), "text", "Ann Bee");
            compare(mockPeople.calls(), ["SetRealName Ann Bee"]);
            // At the top of the list too.
            compare(findChild(view.rootPage, "accountName").text, "Ann Bee");
            tryCompare(find("item-name"), "activeFocus", true);
        }

        // On the Whisplay HAT Plus, where the desktop's chooser had its button
        // off the edge: all of it is there, and a tap is enough.
        function test_my_picture_on_a_small_screen_data() {
            return [{ tag: "upright", width: 480, height: 608 }, { tag: "lying", width: 640, height: 448 }];
        }

        // The button at the top right of a sheet.
        function doneButton(sheet) {
            const look = item => item.text === sheet.doneText && item.visible ? item
                : Array.from(item.children).reduce((found, child) => found ?? look(child), null);
            const button = look(sheet.panel);
            verify(button !== null, "no " + sheet.doneText);
            return button;
        }

        function test_my_picture_on_a_small_screen(data) {
            const width = root.width, height = root.height;
            root.width = data.width;
            root.height = data.height;
            mockLook.reset();
            mockLook.makeAlbum();
            const page = start();
            verify(!find("ownAvatar").pictured);
            page.openChooser();
            const panel = page.chooser.panel;
            tryCompare(panel, "y", page.chooser.height - panel.height);
            tryVerify(() => findChild(page.chooser, "entry-garden 14.png") !== null);
            wait(50);
            const picture = findChild(page.chooser, "entry-garden 14.png");
            const at = picture.mapToItem(root, 0, 0);
            verify(at.x >= 0 && at.y >= 0 && at.x + picture.width <= root.width && at.y + picture.height <= root.height);
            mouseClick(picture);
            // Large first, with Choose still in the window.
            const choose = doneButton(page.chooser);
            const there = choose.mapToItem(root, 0, 0);
            verify(page.chooser.opened && there.x + choose.width <= root.width && there.y >= 0);
            verify(!find("ownAvatar").pictured);
            mouseClick(choose);
            tryVerify(() => !page.chooser.visible);
            tryCompare(find("ownAvatar"), "pictured", true);
            root.width = width;
            root.height = height;
        }

        function test_my_picture() {
            const page = start();
            page.openChooser();
            tryVerify(() => page.chooser !== null && page.chooser.visible);
            compare(page.chooser.currentFolder, page.users.startFolder);
            page.chooser.reject();
            tryVerify(() => !page.chooser.visible);
            // Off screen no compositor gives the window the keyboard back.
            root.Window.window.requestActivate();
            tryVerify(() => root.Window.window.activeFocusItem !== null);
            page.users.setOwnPicture(mockPeople.picture());
            tryCompare(find("ownAvatar"), "pictured", true);
            tryCompare(findChild(view.rootPage, "account"), "picture", Person.picture);
            tryCompare(find("pictureOff"), "visible", true);
            tryCompare(find("pictureOff"), "enabled", true);
            show(find("pictureOff"));
            tryCompare(find("ownAvatar"), "pictured", false);
            verify(!find("pictureOff").visible);
        }

        function changePassword(old) {
            start();
            show(find("item-password"));
            const sheet = find("passwordSheet");
            tryCompare(sheet, "opened", true);
            type(old);
            keyClick(Qt.Key_Return);
            type("pear cake");
            keyClick(Qt.Key_Return);
            verify(!sheet.doneEnabled);
            type("pear cake");
            verify(sheet.doneEnabled);
            keyClick(Qt.Key_Return);
            tryCompare(sheet, "opened", false);
            // Nothing that was typed stays.
            compare(findChild(sheet, "oldPassword").text + findChild(sheet, "freshPassword").text, "");
            tryCompare(find("messageAlert"), "opened", true);
        }

        function test_my_password() {
            changePassword("apple pie");
            compare(find("messageAlert").message, "Your password was changed.");
            compare(mockPeople.password(), "pear cake");
        }

        function test_not_my_password() {
            changePassword("apple");
            compare(find("messageAlert").message, "That was not your password.");
            compare(mockPeople.password(), "apple pie");
        }

        function test_my_passcode() {
            start();
            show(find("item-passcode"));
            tryCompare(view, "settled", true);
            compare(view.navigator.currentPage, "lock-screen");
        }

        function test_add_somebody() {
            start();
            show(find("item-add-user"));
            const sheet = find("addSheet");
            tryCompare(sheet, "opened", true);
            type("Bob Two");
            compare(findChild(sheet, "newLogin").text, "bob2");
            keyClick(Qt.Key_Return);
            // Their own login name stays when the name changes.
            findChild(sheet, "newLogin").selectAll();
            type("bobby");
            findChild(sheet, "newName").forceActiveFocus();
            keyClick(Qt.Key_End);
            type("o");
            compare(findChild(sheet, "newLogin").text, "bobby");
            findChild(sheet, "newPassword").forceActiveFocus();
            type("secret");
            keyClick(Qt.Key_Return);
            type("secreT");
            verify(!sheet.doneEnabled);
            compare(findChild(sheet, "newProblem").text, "The passwords are not the same.");
            keyClick(Qt.Key_Backspace);
            type("t");
            verify(sheet.doneEnabled);
            mouseClick(findChild(sheet, "newAdministrator"));
            sheet.accept();
            tryCompare(sheet, "opened", false);
            tryVerify(() => findChild(view, "user-bobby") !== null);
            compare(mockPeople.calls(), ["Add bobby Bob Twoo secret true"]);
            compare(findChild(sheet, "newPassword").text, "");
        }

        function test_change_somebody() {
            start();
            choose("bob", 1);
            tryVerify(() => findChild(view, "user-bob")?.value === "Administrator");
            // The row is another one now, and has the keyboard.
            tryVerify(() => find("user-bob").activeFocus);
            choose("bob", 0);
            const sheet = find("nameSheet");
            tryCompare(sheet, "opened", true);
            type("Bobby");
            keyClick(Qt.Key_Return);
            tryVerify(() => findChild(view, "user-bob")?.text === "Bobby");
            choose("bob", 2);
            tryCompare(find("passwordSheet"), "opened", true);
            verify(!findChild(find("passwordSheet"), "oldPassword").visible);
            type("pear cake");
            keyClick(Qt.Key_Return);
            type("pear cake");
            keyClick(Qt.Key_Return);
            tryCompare(find("messageAlert"), "opened", true);
            compare(mockPeople.calls().map(call => call.replace(/ \d+ /, " ")),
                    ["SetAdministrator true", "SetName Bobby", "SetPassword pear cake"]);
        }

        function test_delete_somebody_data() {
            return [{ tag: "keep", key: Qt.Key_Return, call: /^Delete \d+ true$/, says: true },
                    { tag: "escape", key: Qt.Key_Escape, call: null, says: false }];
        }

        function test_delete_somebody(data) {
            start();
            choose("bob", 3);
            const alert = find("deleteAlert");
            tryCompare(alert, "opened", true);
            compare(alert.title, "Delete Bob?");
            // To keep the files is what is chosen already.
            compare(alert.defaultIndex, 0);
            keyClick(data.key);
            tryCompare(alert, "opened", false);
            if (data.call === null) {
                compare(mockPeople.calls(), []);
                return;
            }
            tryVerify(() => findChild(view, "user-bob") === null);
            verify(data.call.test(mockPeople.calls()[0]), mockPeople.calls());
            tryCompare(find("messageAlert"), "opened", true);
            compare(find("messageAlert").message, "Bob\u2019s files are in /home/bob. Only administrators can open them.");
            keyClick(Qt.Key_Return);
            tryCompare(find("item-add-user"), "activeFocus", true);
        }

        function test_what_cannot_be_done() {
            start();
            mockPeople.fail("SetAdministrator", "the computer needs an administrator, and this is the only one");
            choose("cleo", 1);
            tryCompare(find("messageAlert"), "opened", true);
            compare(find("messageAlert").message, "The computer needs an administrator, and this is the only one.");
            keyClick(Qt.Key_Return);
            tryCompare(find("messageAlert"), "visible", false);
            // Who puts the password prompt away is told nothing.
            mockPeople.fail("SetAdministrator", "Cancelled");
            choose("cleo", 1);
            tryCompare(view.topPage.users, "busy", false);
            verify(!find("messageAlert").opened);
        }

        function test_found_by_search() {
            const page = start("users/add-user");
            tryCompare(page, "highlightedItem", "add-user");
            view.rootPage.searchText = "avatar";
            tryCompare(view.search, "count", 1);
        }

        // All fields can be reached on the Whisplay.
        function test_the_sheet_on_a_small_screen() {
            root.width = 480;
            root.height = 400;
            start();
            show(find("item-add-user"));
            const sheet = find("addSheet");
            tryCompare(sheet, "opened", true);
            tryVerify(() => sheet.panel.y === sheet.panel.restY);
            const last = findChild(sheet, "newAgain");
            last.forceActiveFocus();
            tryVerify(() => last.mapToItem(sheet, 0, last.height).y <= sheet.height);
            sheet.reject();
            root.width = 760;
            root.height = 900;
        }
    }
}
