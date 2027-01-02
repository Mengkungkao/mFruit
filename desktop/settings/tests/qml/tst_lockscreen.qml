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

        // The page with its settings, as after the password.
        function start(path) {
            const page = startShut(path);
            page.opened = true;
            find("item-screen-off").forceActiveFocus();
            waitForPolish(root.Window.window);
            return page;
        }

        function startShut(path) {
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
            // Nor is the page locked.
            verify(!startShut("lock-screen").shut);
            const row = find("item-ask-password");
            verify(!row.enabled);
            compare(row.value, "Never");
            mouseClick(row);
            verify(!find("delaySheet").opened);
        }

        // Nothing of the page shows before the person has said who they are.
        function startWithGate(passcode) {
            if (!mockBus)
                skip("needs dbus-daemon and python3-dbusmock");
            mockBus.configureSystem({});
            mockBus.setPasscode(passcode);
            mockBus.setPasscodeSpent(false);
            mockBus.setPasscodeWait(0, 0);
            const page = startShut("lock-screen/ask-password");
            verify(page.shut && find("lockGate").visible);
            for (const name of ["item-screen-off", "item-ask-password", "item-lock-now", "item-passcode"])
                verify(!find(name).visible, name);
            return page;
        }

        function verifyOpen(page) {
            tryCompare(page, "shut", false);
            verify(!find("lockGate").visible);
            for (const name of ["item-screen-off", "item-ask-password", "item-lock-now", "item-passcode"])
                verify(find(name).visible, name);
            verify(find("item-screen-off").activeFocus);
            // The setting that was asked for, once there is something to see.
            tryCompare(page, "highlightedItem", "ask-password");
        }

        function test_the_passcode_opens_the_page() {
            const page = startWithGate("123456");
            const pane = find("gatePane");
            compare(find("gateTitle").text, "Enter Your Passcode");
            verify(!find("gatePassword").visible);
            compare(page.highlightedItem, "");
            tap("000000");
            tryCompare(pane, "errorText", "Wrong passcode. Try again.");
            verify(page.shut);
            tap("123456");
            verifyOpen(page);
            compare(mockBus.systemCalls("Check").length, 2);
            compare(mockBus.systemCalls("Confirm").length, 0);
            // Each time anew.
            view.navigator.open("sound");
            tryCompare(view, "settled", true);
            view.navigator.open("lock-screen");
            tryCompare(view, "settled", true);
            verify(view.topPage !== page && view.topPage.shut);
        }

        function test_typed_on_a_keyboard_it_opens_the_page() {
            mockAccount.connectKeyboard(true);
            const page = startWithGate("123456");
            verify(!find("passcodePad").visible);
            for (const digit of "123456")
                keyClick(digit);
            verifyOpen(page);
            mockAccount.connectKeyboard(false);
        }

        function test_the_password_opens_the_page_data() {
            return [{ tag: "no passcode", code: "", spent: false }, { tag: "wrong too often", code: "123456", spent: true }];
        }
        function test_the_password_opens_the_page(data) {
            const page = startWithGate(data.code);
            mockBus.setPasscodeSpent(data.spent);
            page.passcode.refresh();
            const row = find("gatePassword");
            verify(row.visible && !find("gatePane").visible);
            // Not their password, and then theirs.
            mockBus.configureSystem({}, true);
            row.forceActiveFocus();
            keyClick(Qt.Key_Return);
            tryCompare(find("passcodeAlert"), "opened", true);
            compare(find("passcodeAlert").title, "The settings stay locked");
            keyClick(Qt.Key_Return);
            tryCompare(find("passcodeAlert"), "opened", false);
            verify(page.shut);
            mockBus.configureSystem({});
            mouseClick(row);
            verifyOpen(page);
            mockBus.setPasscodeSpent(false);
        }

        function test_the_password_instead_of_the_passcode() {
            const page = startWithGate("123456");
            mouseClick(findChild(find("gatePane"), "usePassword"));
            verifyOpen(page);
            compare(mockBus.systemCalls("Check").length, 0);
            compare(mockBus.systemCalls("Confirm").length, 1);
        }

        function test_the_page_waits_too() {
            const page = startWithGate("123456");
            mockBus.setPasscodeWait(300, 300);
            tap("000000");
            tryVerify(() => find("lockGate").held);
            verify(!find("gatePane").visible);
            compare(find("gatePane").errorText, "");
            verify(/^Try again in [45] minutes$/.test(find("waitText").text), find("waitText").text);
            for (const digit of "123456")
                keyClick(digit);
            verify(page.shut);
            tryCompare(find("gateWait"), "opacity", 1);
            mouseClick(find("waitOther"));
            verifyOpen(page);
            mockBus.setPasscodeWait(0, 0);
        }

        // All of it is there on the Whisplay, and large enough for a finger.
        function test_the_gate_on_a_small_screen_data() {
            return [{ tag: "lying", w: 640, h: 440 }, { tag: "upright", w: 480, h: 600 }];
        }
        function test_the_gate_on_a_small_screen(data) {
            root.width = data.w;
            root.height = data.h;
            const page = startWithGate("123456");
            verify(!find("gateTitle").visible);
            compare(findChild(find("lockGate"), "passcodeMessage").text, "Enter your passcode");
            for (const name of ["passcodeMessage", "passcodeDots", "passcode 1", "passcode 0", "usePassword"]) {
                const item = findChild(find("lockGate"), name);
                const at = item.mapToItem(view, 0, 0);
                verify(at.x >= 0 && at.x + item.width <= data.w, name + " " + at);
                verify(at.y >= 0 && at.y + item.height <= data.h, name + " " + at + " of " + data.h);
            }
            verify(find("passcode 1").width >= 44);
            root.width = 760;
            root.height = 800;
        }

        function tap(digits) {
            for (const digit of digits)
                mouseClick(findChild(find(find("passcodeSheet").opened ? "passcodeSheet" : "lockGate"), "passcode " + digit));
        }

        function type(text) {
            for (const letter of text)
                keyClick(letter);
        }

        // The page's gate has the same pane.
        function inSheet(name) {
            return findChild(find("passcodeSheet"), name);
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
            tryCompare(sheet, "opened", true);
            compare(inSheet("passcodeMessage").text, "Choose six digits");
            verify(!inSheet("usePassword").visible);
            tryVerify(() => sheet.panel.y === sheet.panel.restY);
            tap("123456");
            compare(inSheet("passcodeMessage").text, "Enter them again");
            // Not the same: from the start.
            tap("123450");
            compare(inSheet("passcodeMessage").text, "They were not the same. Start again.");
            verify(sheet.opened);
            compare(mockBus.systemCalls("Set").length, 0);
            tap("654321");
            compare(inSheet("passcodeMessage").text, "Enter them again");
            verify(!inSheet("passcodeProof").visible);
            tap("654321");
            // Then the password: nothing changes without it.
            tryCompare(inSheet("passcodeProof"), "visible", true);
            verify(!inSheet("passcodePane").visible);
            const field = inSheet("proofField");
            verify(field.activeFocus);
            compare(field.echoMode, TextInput.Password);
            keyClick(Qt.Key_Return);
            compare(mockBus.systemCalls("Set").length, 0);
            type("pear");
            keyClick(Qt.Key_Return);
            tryCompare(inSheet("proofProblem"), "text", "That was not your password. Try again.");
            compare(field.text, "");
            verify(field.activeFocus && sheet.opened);
            compare(mockBus.passcode(), "");
            type("apple");
            mouseClick(findChild(field, "submitButton"));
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
            verify(!inSheet("passcodePad").visible);
            type("222222222222");
            verify(inSheet("proofField").activeFocus);
            type("apple");
            keyClick(Qt.Key_Return);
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
            // And at the password, which is not kept.
            keyClick(Qt.Key_Return);
            tryCompare(sheet, "opened", true);
            compare(inSheet("passcodeMessage").text, "Choose six digits");
            type("333333333333app");
            keyClick(Qt.Key_Escape);
            tryCompare(sheet, "opened", false);
            compare(inSheet("proofField").text, "");
            compare(mockBus.passcode(), "222222");
            mockAccount.connectKeyboard(false);
        }

        function test_turn_it_off() {
            startWithPasscode("111111");
            const row = find("item-passcode");
            const sheet = find("passcodeSheet");
            mouseClick(find("passcodeOff"));
            tryCompare(sheet, "opened", true);
            compare(sheet.title, "Turn Off Passcode");
            verify(!inSheet("passcodePane").visible);
            compare(inSheet("proofMessage").text, "Enter your password to turn off the passcode.");
            type("pear");
            keyClick(Qt.Key_Return);
            tryCompare(inSheet("proofProblem"), "visible", true);
            compare(mockBus.passcode(), "111111");
            type("apple");
            keyClick(Qt.Key_Return);
            tryCompare(sheet, "opened", false);
            tryCompare(row, "text", "Turn On Passcode");
            compare(mockBus.passcode(), "");
            verify(!find("passcodeOff").visible);
            tryCompare(row, "activeFocus", true);
        }

        function test_without_the_service() {
            startWithPasscode("111111");
            mockBus.removeSystem();
            mouseClick(find("passcodeOff"));
            tryCompare(find("passcodeSheet"), "opened", true);
            type("apple");
            keyClick(Qt.Key_Return);
            tryCompare(find("passcodeAlert"), "opened", true);
            verify(!find("passcodeSheet").opened);
            keyClick(Qt.Key_Return);
            tryCompare(find("passcodeAlert"), "opened", false);
            compare(mockBus.passcode(), "111111");
        }

        // One from before it opened them says what to do.
        function test_the_saved_passwords() {
            startWithPasscode("111111");
            const list = find("item-passcode").parent;
            const footer = () => {
                for (let item = list; item; item = item.parent)
                    if (item.footer !== undefined)
                        return item.footer;
            };
            verify(footer().includes("not your saved passwords yet: Change Passcode does that."), footer());
            mockBus.setPasscodeOpensSaved(true);
            view.topPage.passcode.refresh();
            verify(footer().startsWith("Six digits that open the login screen, the lock screen and your saved passwords."));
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
            verify(inSheet("passcode 1").width >= 44);
            const pane = inSheet("passcodePane");
            const at = pane.mapToItem(sheet, 0, 0);
            verify(at.y >= 60 && at.y + pane.height <= sheet.height, at.y + " " + pane.height + " of " + sheet.height);
            // The password's field is clear of the on-screen keyboard.
            tap("123456123456");
            const proof = inSheet("passcodeProof");
            tryCompare(proof, "visible", true);
            const under = proof.mapToItem(sheet, 0, proof.height).y;
            verify(proof.mapToItem(sheet, 0, 0).y >= 60 && under <= sheet.height * 0.65, under + " of " + sheet.height);
            keyClick(Qt.Key_Escape);
            root.width = 760;
            root.height = 800;
        }

        // With a keyboard there are no number buttons, and the sheet is low:
        // the password and what is wrong with it have room all the same.
        function test_the_sheet_with_a_keyboard() {
            mockAccount.connectKeyboard(true);
            startWithPasscode("111111");
            mouseClick(find("passcodeOff"));
            const sheet = find("passcodeSheet");
            tryCompare(sheet, "opened", true);
            type("pear");
            keyClick(Qt.Key_Return);
            const problem = inSheet("proofProblem");
            tryCompare(problem, "visible", true);
            tryVerify(() => sheet.panel.y === sheet.panel.restY);
            const under = problem.mapToItem(sheet, 0, problem.height).y;
            verify(under + 16 <= sheet.height, under + " of " + sheet.height);
            mockAccount.connectKeyboard(false);
        }

        function test_found_by_search() {
            const page = start("lock-screen/screen-off");
            compare(page.pageId, "lock-screen");
            view.rootPage.searchText = "blank";
            tryCompare(view.search, "count", 1);
        }
    }
}
