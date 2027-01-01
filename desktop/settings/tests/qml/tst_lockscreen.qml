// The Lock Screen page with the mouse and the keyboard, against GNOME's
// settings in memory (mockLook of tst_qml.cpp): when the screen turns off,
// as chosen here and by another program; and the passcode, against a stand-in
// for mfruitos-system (mockBus).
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

        function tap(digits) {
            for (const digit of digits)
                mouseClick(find("passcode " + digit));
        }

        function startWithPasscode(passcode) {
            if (!mockBus)
                skip("needs dbus-daemon and python3-dbusmock");
            mockBus.configureSystem({});
            mockBus.setPasscode(passcode);
            start("lock-screen/passcode");
        }

        function test_turn_the_passcode_on() {
            startWithPasscode("");
            const row = find("item-passcode");
            const sheet = find("passcodeSheet");
            compare(row.text, "Turn On Passcode");
            verify(!find("passcodeOff").visible);
            mouseClick(row);
            // First mfruitos-system asks for the password.
            tryCompare(sheet, "opened", true);
            compare(mockBus.systemCalls("Authorize").length, 1);
            compare(find("passcodeMessage").text, "Choose six digits");
            verify(!find("usePassword").visible);
            tryVerify(() => sheet.panel.y === sheet.panel.restY);
            tap("123456");
            compare(find("passcodeMessage").text, "Enter them again");
            // Not the same: from the start.
            tap("123450");
            compare(find("passcodeMessage").text, "They were not the same. Start again.");
            verify(sheet.opened);
            compare(mockBus.systemCalls("Set").length, 0);
            tap("654321");
            compare(find("passcodeMessage").text, "Enter them again");
            tap("654321");
            tryCompare(sheet, "opened", false);
            tryCompare(row, "text", "Change Passcode");
            compare(mockBus.passcode(), "654321");
            verify(find("passcodeOff").visible);
            verify(row.activeFocus);
        }

        function test_change_it_with_a_keyboard() {
            mockAccount.connectKeyboard(true);
            startWithPasscode("111111");
            const row = find("item-passcode");
            compare(row.text, "Change Passcode");
            row.forceActiveFocus();
            keyClick(Qt.Key_Return);
            const sheet = find("passcodeSheet");
            tryCompare(sheet, "opened", true);
            verify(!find("passcodePad").visible);
            for (const digit of "222222222222")
                keyClick(digit);
            tryCompare(sheet, "opened", false);
            tryVerify(() => mockBus.passcode() === "222222");
            // Left as it is.
            tryCompare(row, "enabled", true);
            keyClick(Qt.Key_Return);
            tryCompare(sheet, "opened", true);
            keyClick("3");
            keyClick(Qt.Key_Escape);
            tryCompare(sheet, "opened", false);
            compare(mockBus.passcode(), "222222");
            verify(row.activeFocus);
            mockAccount.connectKeyboard(false);
        }

        function test_turn_it_off() {
            startWithPasscode("111111");
            const row = find("item-passcode");
            mouseClick(find("passcodeOff"));
            tryCompare(row, "text", "Turn On Passcode");
            compare(mockBus.passcode(), "");
            verify(!find("passcodeOff").visible);
            tryCompare(row, "activeFocus", true);
        }

        function test_not_their_password() {
            startWithPasscode("111111");
            mockBus.configureSystem({}, true);
            mouseClick(find("item-passcode"));
            tryCompare(find("passcodeAlert"), "opened", true);
            compare(find("passcodeAlert").message, "That was not your password.");
            verify(!find("passcodeSheet").opened);
            keyClick(Qt.Key_Return);
            tryCompare(find("passcodeAlert"), "opened", false);
            compare(mockBus.passcode(), "111111");
        }

        // A person without a password needs no passcode either.
        function test_no_passcode_without_a_password() {
            mockAccount.setPassword(false);
            start("lock-screen");
            verify(!find("item-passcode").visible);
        }

        // All of it is there on the Whisplay, and large enough for a finger.
        function test_the_sheet_on_a_small_screen() {
            root.width = 640;
            root.height = 400;
            startWithPasscode("");
            mouseClick(find("item-passcode"));
            const sheet = find("passcodeSheet");
            tryCompare(sheet, "opened", true);
            tryVerify(() => sheet.panel.y === sheet.panel.restY);
            verify(find("passcode 1").width >= 44);
            const pane = find("passcodePane");
            const at = pane.mapToItem(sheet, 0, 0);
            verify(at.y >= 60 && at.y + pane.height <= sheet.height, at.y + " " + pane.height + " of " + sheet.height);
            keyClick(Qt.Key_Escape);
            root.width = 760;
            root.height = 800;
        }

        function test_found_by_search() {
            const page = start("lock-screen/screen-off");
            compare(page.pageId, "lock-screen");
            view.rootPage.searchText = "blank";
            tryCompare(view.search, "count", 1);
        }
    }
}
