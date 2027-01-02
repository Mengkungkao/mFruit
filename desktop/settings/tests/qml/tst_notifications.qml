// The Notifications page with the mouse and the keyboard, against GNOME's
// settings in memory and apps of the tests' own (mockLook of tst_qml.cpp).
import QtQuick
import QtTest
import MFruit
import MFruit.Settings

Item {
    id: root

    width: 760
    height: 1100

    Component {
        id: settings

        SettingsView {
            anchors.fill: parent
            focus: true
        }
    }

    NotificationChoices {
        id: choices
    }

    TestCase {
        name: "Notifications"
        when: windowShown

        property SettingsView view: null

        function find(name, parent) {
            const found = findChild(parent ?? view, name);
            verify(found !== null, "no " + name);
            return found;
        }

        function start(path) {
            view = createTemporaryObject(settings, root, { startPath: path ?? "notifications" });
            verify(view !== null);
            tryCompare(view, "settled", true);
            waitForPolish(root.Window.window);
            return view.topPage;
        }

        function init() {
            mockLook.reset();
        }

        function cleanup() {
            root.width = 760;
            mockLook.reset();
        }

        // Chooses in the page's sheet.
        function choose(page, text) {
            tryCompare(page.choiceSheet, "opened", true);
            const index = page.choiceSheet.choices.findIndex(choice => choice.text === text);
            verify(index >= 0, text);
            const list = find("choiceList", page.choiceSheet);
            while (list.currentIndex !== index)
                keyClick(list.currentIndex < index ? Qt.Key_Down : Qt.Key_Up);
            keyClick(Qt.Key_Return);
            tryCompare(page.choiceSheet, "opened", false);
        }

        function test_doNotDisturb() {
            const page = start();
            const row = find("item-do-not-disturb");
            compare(row.checked, false);
            mouseClick(row);
            tryCompare(choices, "doNotDisturb", true);
            compare(row.checked, true);
            // None to try meanwhile.
            compare(find("item-try-banner").canAct, false);
            // And as Control Centre changes it.
            choices.doNotDisturb = false;
            tryCompare(row, "checked", false);
            compare(find("item-try-banner").canAct, true);
        }

        function test_theKeyboardStartsOnIt() {
            start();
            view.forceActiveFocus();
            const row = find("item-do-not-disturb");
            row.forceActiveFocus(Qt.TabFocusReason);
            keyClick(Qt.Key_Space);
            tryCompare(choices, "doNotDisturb", true);
        }

        function test_tabOrder() {
            // The session test goes this way to the button.
            start();
            view.forceActiveFocus();
            find("item-do-not-disturb").forceActiveFocus(Qt.TabFocusReason);
            for (const name of ["item-quiet-hours", "item-banner-time", "item-try-banner"]) {
                keyClick(Qt.Key_Tab);
                verify(find(name).activeFocus, name);
            }
            keyClick(Qt.Key_Tab);
            verify(find("item-try-banner").button.activeFocus);
        }

        function test_quietHours() {
            const page = start();
            const row = find("item-quiet-hours");
            compare(find("quietFrom").visible, false);
            mouseClick(row);
            tryCompare(choices, "quietHours", true);
            const from = find("quietFrom");
            tryCompare(from, "visible", true);
            waitForPolish(root.Window.window);
            compare(from.value, Qt.formatTime(new Date(2027, 0, 1, 22, 0), page.clock.timeFormat));
            compare(find("quietTo").value, Qt.formatTime(new Date(2027, 0, 1, 7, 0), page.clock.timeFormat));

            mouseClick(from);
            tryCompare(page.timeSheet, "opened", true);
            compare(page.timeSheet.title, "From");
            compare(page.timeSheet.hour, 22);
            keyClick(Qt.Key_Up);
            keyClick(Qt.Key_Right);
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Return);
            tryCompare(choices, "quietFrom", 23 * 60 + 59);
            compare(choices.quietTo, 420);
            tryCompare(page.timeSheet, "opened", false);

            // Cancelled: as it was.
            mouseClick(find("quietTo"));
            tryCompare(page.timeSheet, "opened", true);
            compare(page.timeSheet.title, "To");
            compare(page.timeSheet.hour, 7);
            keyClick(Qt.Key_Up);
            keyClick(Qt.Key_Escape);
            tryCompare(page.timeSheet, "opened", false);
            compare(choices.quietTo, 420);
            compare(choices.quietFrom, 23 * 60 + 59);
        }

        function test_theSameTimes() {
            start();
            const group = find("quietGroup");
            const usual = group.footer;
            choices.quietHours = true;
            choices.quietTo = choices.quietFrom;
            tryVerify(() => group.footer !== usual);
            choices.quietTo = 420;
            tryVerify(() => group.footer === usual);
        }

        function test_bannerTime() {
            const page = start();
            const row = find("item-banner-time");
            compare(row.value, "5 Seconds");
            mouseClick(row);
            choose(page, "10 Seconds");
            compare(choices.bannerSeconds, 10);
            compare(row.value, "10 Seconds");
            mouseClick(row);
            choose(page, "Until Closed");
            compare(choices.bannerSeconds, 0);
            compare(row.value, "Until Closed");
            // Chosen elsewhere.
            choices.bannerSeconds = 20;
            tryCompare(row, "value", "20 Seconds");
        }

        function test_noShell() {
            // Nothing shows notifications in these tests.
            const page = start();
            const row = find("item-try-banner");
            mouseClick(row.button);
            tryCompare(page.messageAlert, "opened", true);
            verify(page.messageAlert.message !== "");
        }

        function test_noAppYet() {
            start();
            verify(find("noApps").visible);
        }

        function test_apps() {
            mockLook.installApp("org.example.Mail.desktop", "Mail");
            mockLook.addNotifyingApp("org.example.Mail.desktop");
            mockLook.addNotifyingApp("backup");
            const page = start();
            compare(findChild(view, "noApps"), null);
            const row = find("app-org.example.Mail.desktop");
            compare(row.text, "Mail");
            compare(row.value, "Banners");
            compare(find("app-backup").text, "backup");
            mouseClick(row);
            choose(page, "Quietly");
            compare(choices.show("org.example.Mail.desktop"), NotificationChoices.Quietly);
            compare(row.value, "Quietly");
            compare(find("app-backup").value, "Banners");
            // The keyboard is back on the row.
            tryCompare(row, "activeFocus", true);
            keyClick(Qt.Key_Return);
            choose(page, "Off");
            compare(choices.show("org.example.Mail.desktop"), NotificationChoices.Off);
            compare(row.value, "Off");

            // One more while the page is open.
            mockLook.addNotifyingApp("another");
            tryVerify(() => findChild(view, "app-another") !== null);
        }

        function test_narrow() {
            mockLook.addNotifyingApp("A Sender With a Name That Is Much Too Long for the Window It Is In");
            root.width = 320;
            const page = start();
            choices.quietHours = true;
            waitForPolish(root.Window.window);
            verify(page.flickable.contentWidth <= root.width);
            for (const name of ["item-do-not-disturb", "item-quiet-hours", "item-banner-time", "item-try-banner"]) {
                const row = find(name);
                verify(row.mapToItem(view, row.width, 0).x <= root.width, name);
                verify(row.height >= Theme.space.touchTarget, name);
            }
        }

        function test_fromSearch() {
            const page = start("notifications/banner-time");
            tryCompare(page, "highlightedItem", "banner-time");
        }
    }
}
