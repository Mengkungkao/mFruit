// The Storage page with the mouse and the keyboard: the space in use and
// what uses it, in folders of the tests' own (mockPlaces of tst_qml.cpp);
// the Bin; the downloaded packages, against a stand-in for mfruitos-system
// (mockBus); and the USB drives, against one for UDisks (mockDisks), which
// also plays the desktop that opens mFruit Store and the file manager.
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
        name: "Storage"
        when: windowShown

        property SettingsView view: null
        // Never twice at one place, which would be a double click.
        property int clicks: 0

        function initTestCase() {
            if (mockDisks === null)
                skip("needs dbus-daemon and python3-dbusmock");
        }

        function init() {
            root.width = 760;
            Theme.reduceMotion = true;
            mockPlaces.reset();
            mockDisks.reset();
            mockBus.configureSystem({ hostname: "kitchen" });
        }

        function cleanupTestCase() {
            if (mockBus)
                mockBus.resetSystem("GB");
        }

        function find(name, parent) {
            const found = findChild(parent ?? view, name);
            verify(found !== null, "no " + name);
            return found;
        }

        function start(path) {
            view = createTemporaryObject(settings, root, { startPath: path ?? "storage" });
            verify(view !== null);
            tryCompare(view, "settled", true);
            return view.topPage;
        }

        // The page, with everything counted.
        function startPage(path) {
            const page = start(path);
            tryCompare(page.storage, "measuring", false);
            return page;
        }

        function click(item) {
            clicks += 1;
            mouseClick(item, item.width / 2 - 8 + 4 * (clicks % 5), item.height / 2);
        }

        function button(row) {
            return find("actionButton", find(row));
        }

        function test_what_uses_it() {
            const page = startPage();
            compare(find("usedText").text, "6.9 GB of 31.3 GB used");
            compare(find("availableText").text, "24.4 GB available");
            compare(find("spaceGroup").footer, "");
            compare(find("item-apps").value, "600 MB");
            compare(find("item-files").value, page.part("files").text);
            verify(find("item-files").value.endsWith(" KB"), find("item-files").value);
            compare(find("item-packages").value, page.part("packages").text);
            compare(find("item-bin").value, page.part("bin").text);
            compare(find("systemRow").value, "6.3 GB");
            compare(find("item-used").Accessible.name, "6.9 GB of 31.3 GB used, 24.4 GB available");
            verify(find("item-apps").activeFocus);
        }

        // The bar is as full as the card, and its colours are the rows'.
        function test_the_bar() {
            startPage();
            const bar = find("bar");
            fuzzyCompare(find("barUsed").width / bar.width, 0.2197, 0.002);
            const apps = find("bar-apps");
            fuzzyCompare(apps.width / bar.width, 0.6e9 / 31268536320, 0.002);
            compare(apps.x, 0);
            verify(Qt.colorEqual(apps.shade, find("item-apps").glyphColor));
            // However little it is, it can be seen.
            verify(find("bar-bin").width >= 2);
            compare(find("bar-files").x, apps.width);
            verify(find("bar-bin").x + find("bar-bin").width < find("barUsed").width);
        }

        // It is there at once, and says what it does not know yet.
        function test_opens_before_it_has_counted() {
            mockPlaces.holdPackages(true);
            const page = start();
            compare(find("usedText").text, "6.9 GB of 31.3 GB used");
            fuzzyCompare(find("barUsed").width / find("bar").width, 0.2197, 0.002);
            compare(find("item-apps").value, "Counting\u2026");
            compare(find("systemRow").value, "Counting\u2026");
            verify(!find("bar-apps").visible);
            // The quick ones are there already.
            tryCompare(page, "counted", false);
            tryVerify(() => find("item-packages").value === page.part("packages").text);
            mockPlaces.holdPackages(false);
            tryCompare(find("item-apps"), "value", "600 MB");
            tryCompare(find("systemRow"), "value", "6.3 GB");
            verify(find("bar-apps").visible);
        }

        function test_almost_full() {
            mockPlaces.setSpace(31268536320, 1.1e9);
            startPage();
            verify(find("spaceGroup").footer.includes("almost full"), find("spaceGroup").footer);
            verify(Qt.colorEqual(find("availableText").color, Theme.color.danger));
        }

        function test_opens_the_store_and_the_files() {
            startPage();
            click(find("item-apps"));
            tryVerify(() => mockDisks.calls().length === 1);
            click(find("item-files"));
            tryVerify(() => mockDisks.calls().length === 2);
            compare(mockDisks.calls()[0].trim(), "Launch org.mfruitos.Store.desktop");
            verify(mockDisks.calls()[1].startsWith("Launch pcmanfm.desktop file:///"), mockDisks.calls()[1]);
        }

        function test_nothing_opens_the_files() {
            const page = startPage();
            mockPlaces.setFileManager("");
            click(find("item-files"));
            tryVerify(() => page.messageAlert.opened);
            compare(page.messageAlert.title, "Could not open your files");
            compare(page.messageAlert.message, "There is no file manager on this computer.");
            keyClick(Qt.Key_Return);
            tryVerify(() => find("item-files").activeFocus);
        }

        function test_empties_the_bin() {
            const page = startPage();
            const empty = button("item-bin");
            compare(empty.text, "Empty\u2026");
            click(empty);
            tryVerify(() => page.binAlert.opened);
            verify(page.binAlert.message.includes("cannot be undone"), page.binAlert.message);
            // Not without a yes.
            keyClick(Qt.Key_Escape);
            tryVerify(() => !page.binAlert.opened);
            verify(mockPlaces.exists("home/.local/share/Trash/files/old"));
            click(empty);
            tryVerify(() => page.binAlert.opened);
            page.binAlert.choose(1);
            tryCompare(find("item-bin"), "value", "Empty");
            verify(!mockPlaces.exists("home/.local/share/Trash/files/old"));
            verify(mockPlaces.exists("home/letter"));
            // Nothing to empty; the keyboard is where it was.
            verify(!empty.enabled);
            verify(find("item-bin").activeFocus);
            verify(!find("bar-bin").visible);
        }

        function test_a_bin_that_cannot_be_emptied() {
            const page = startPage();
            mockPlaces.spoilBin();
            click(button("item-bin"));
            tryVerify(() => page.binAlert.opened);
            page.binAlert.choose(1);
            tryVerify(() => page.messageAlert.opened);
            compare(page.messageAlert.title, "Could not empty the Bin");
            verify(page.messageAlert.message !== "");
        }

        function test_clears_the_packages() {
            const page = startPage();
            const clear = button("item-packages");
            compare(clear.text, "Clear");
            // What apt does with them.
            mockPlaces.remove("archives/vlc.deb");
            click(clear);
            tryVerify(() => mockBus.systemCalls("ClearPackages").length === 1);
            tryCompare(find("item-packages"), "value", "None");
            verify(!clear.enabled);
            verify(find("item-packages").activeFocus);
            verify(!page.messageAlert.opened);
        }

        function test_packages_not_cleared_data() {
            return [
                { tag: "no administrator", deny: true, apt: "", message: "Only an administrator can change this." },
                { tag: "installing", deny: false,
                  apt: "E: Could not get lock /var/cache/apt/archives/lock. It is held by process 412 (apt-get)",
                  message: "Something is being installed or updated. Try again when it is done." }
            ];
        }

        function test_packages_not_cleared(data) {
            mockBus.configureSystem({}, data.deny);
            mockBus.failClearing(data.apt);
            const page = startPage();
            const size = find("item-packages").value;
            click(button("item-packages"));
            tryVerify(() => page.messageAlert.opened);
            compare(page.messageAlert.title, "Could not clear the packages");
            compare(page.messageAlert.message, data.message);
            keyClick(Qt.Key_Return);
            tryVerify(() => !page.messageAlert.opened);
            compare(find("item-packages").value, size);
            verify(button("item-packages").enabled);
        }

        // The password prompt put away: nothing changed, and nothing to say.
        function test_clearing_cancelled() {
            const page = startPage();
            mockBus.cancelPrompts();
            click(button("item-packages"));
            tryVerify(() => mockBus.systemCalls("ClearPackages").length === 1);
            tryVerify(() => button("item-packages").enabled);
            verify(!page.messageAlert.opened);
        }

        // Without mfruitos-system nothing can clear them.
        function test_without_the_service() {
            mockBus.removeSystem();
            const page = startPage();
            tryCompare(page.system, "missing", true);
            verify(!button("item-packages").visible);
            compare(find("item-packages").value, page.part("packages").text);
        }

        function test_with_the_keyboard() {
            const page = startPage();
            for (const name of ["item-files", "item-packages"]) {
                keyClick(Qt.Key_Tab);
                verify(find(name).activeFocus, name);
            }
            keyClick(Qt.Key_Tab);
            verify(button("item-packages").activeFocus);
            keyClick(Qt.Key_Tab);
            verify(find("item-bin").activeFocus);
            keyClick(Qt.Key_Tab);
            verify(button("item-bin").activeFocus);
            keyClick(Qt.Key_Return);
            tryVerify(() => page.binAlert.opened);
            // Enter alone does nothing that cannot be undone.
            keyClick(Qt.Key_Return);
            verify(page.binAlert.opened);
            keyClick(Qt.Key_Escape);
            tryVerify(() => !page.binAlert.opened);
            verify(find("item-bin").activeFocus);
            verify(mockPlaces.exists("home/.local/share/Trash/files/old"));

            // Along the alert's buttons, and round again: none of the page's.
            keyClick(Qt.Key_Tab);
            keyClick(Qt.Key_Return);
            tryVerify(() => page.binAlert.opened);
            compare(page.binAlert.current, -1);
            for (const step of [[Qt.Key_Tab, 0], [Qt.Key_Tab, 1], [Qt.Key_Tab, 0], [Qt.Key_Left, 1],
                                [Qt.Key_Left, 0], [Qt.Key_Right, 1]]) {
                keyClick(step[0]);
                compare(page.binAlert.current, step[1]);
            }
            keyClick(Qt.Key_Tab, Qt.ShiftModifier);
            compare(page.binAlert.current, 0);
            keyClick(Qt.Key_Tab);
            keyClick(Qt.Key_Return);
            tryCompare(find("item-bin"), "value", "Empty");
            verify(!mockPlaces.exists("home/.local/share/Trash/files/old"));
        }

        function test_no_drives() {
            startPage();
            verify(find("noDrives").visible);
            compare(find("item-drives").footer, "");
        }

        function test_ejects_a_drive() {
            const page = startPage();
            const stick = mockDisks.addDrive("Ultra Fit");
            mockPlaces.setSpace(31.9e9, 20e9, "/media/me/PHOTOS");
            mockDisks.addVolume(stick, "PHOTOS", 32e9, "/media/me/PHOTOS");
            // It is there without looking again.
            tryVerify(() => findChild(view, "drive-0") !== null && find("drive-0").text === "PHOTOS");
            compare(find("drive-0").subtitle, "11.9 GB of 31.9 GB used");
            verify(!find("noDrives").visible);

            mockDisks.hold("PowerOff");
            click(button("drive-0"));
            tryCompare(button("drive-0"), "text", "Ejecting\u2026");
            verify(!button("drive-0").enabled);
            compare(find("item-drives").footer, "Leave it connected until it says that it can be unplugged.");
            mockDisks.letGo();
            tryVerify(() => find("noDrives").visible);
            compare(find("item-drives").footer, "\u201cPHOTOS\u201d can be unplugged now.");
            verify(!page.messageAlert.opened);
            // The next one is another matter.
            mockDisks.addVolume(mockDisks.addDrive("Second"), "MUSIC", 64e9);
            tryVerify(() => !find("noDrives").visible);
            compare(find("item-drives").footer, "");
        }

        function test_a_drive_in_use() {
            const stick = mockDisks.addDrive("Stick");
            mockDisks.addVolume(stick, "ONE", 1e9, "/media/me/ONE");
            const page = startPage();
            tryVerify(() => findChild(view, "drive-0") !== null);
            mockDisks.fail("Unmount", "DeviceBusy");
            click(button("drive-0"));
            tryVerify(() => page.messageAlert.opened);
            compare(page.messageAlert.title, "Could not eject \u201cONE\u201d");
            keyClick(Qt.Key_Return);
            tryVerify(() => button("drive-0").enabled);
            compare(button("drive-0").text, "Eject");
        }

        // Counting stops with the page, and General says how much is in use.
        function test_from_general() {
            const page = start("general");
            compare(find("page-storage").value, "6.9 GB of 31.3 GB");
            // What was in use a while ago is not what is in use.
            view.navigator.open("appearance");
            tryCompare(view, "settled", true);
            mockPlaces.setSpace(31268536320, 20e9);
            view.navigator.open("general");
            tryCompare(view, "settled", true);
            compare(find("page-storage").value, "11.3 GB of 31.3 GB");
            verify(!view.storage.active);
            click(find("page-storage"));
            tryCompare(view, "settled", true);
            compare(view.topPage.pageId, "storage");
            verify(view.storage.active);
            view.navigator.back();
            tryCompare(view, "settled", true);
            verify(!view.storage.active);
        }

        function test_from_search() {
            for (const item of ["used", "apps", "files", "packages", "bin", "drives"]) {
                const page = start("storage/" + item);
                tryCompare(page, "highlightedItem", item);
                view.destroy();
                wait(0);
            }
        }

        // In a narrow window everything is on the card and nothing on top of
        // anything else.
        function test_narrow() {
            root.width = 360;
            mockDisks.addVolume(mockDisks.addDrive("A drive with a name that goes on and on"), "", 64e9);
            const page = startPage();
            tryVerify(() => findChild(view, "drive-0") !== null);
            waitForRendering(view);
            for (const name of ["item-packages", "item-bin", "drive-0"]) {
                const row = find(name);
                const at = button(name).mapToItem(row, 0, 0);
                verify(at.x + button(name).width <= row.width, name);
                verify(row.width - row.rightPadding <= at.x, name);
                verify(button(name).height >= Theme.space.touchTarget, name);
            }
            verify(find("availableText").width <= find("item-used").width);
        }
    }
}
