// The Raspberry Pi page with the mouse and the keyboard, against a stand-in
// for mfruitos-system on a private bus (mockBus of tst_qml.cpp): the
// interfaces, remote access, how the Pi starts, and restarting for a change.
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

    TestCase {
        name: "RaspberryPi"
        when: windowShown

        property SettingsView view: null
        // As Raspberry Pi OS leaves a Pi.
        readonly property var fresh: ({ hostname: "kitchen", i2c: false, spi: false, serial: "off", camera: true,
                                        ssh: false, vnc: false, bootTo: "desktop", autologin: "" })

        function find(name, parent) {
            const found = findChild(parent ?? view, name);
            verify(found !== null, "no " + name);
            return found;
        }

        function start(path) {
            view = createTemporaryObject(settings, root, { startPath: path });
            verify(view !== null);
            tryCompare(view, "settled", true);
            return view.topPage;
        }

        // The page, once mfruitos-system answered; values over fresh.
        function startPage(values, deny) {
            mockBus.configureSystem(Object.assign({}, fresh, values ?? {}), deny ?? false);
            const page = start("raspberry-pi");
            tryCompare(page.system, "available", true);
            tryVerify(() => find("item-ssh").mapToItem(view, 0, 0).y > find("item-i2c").mapToItem(view, 0, 0).y + 100);
            return page;
        }

        function whenOpen(sheet) {
            tryVerify(() => sheet.opened && sheet.panel.y + sheet.panel.height < view.height + 1);
            return sheet;
        }

        function set() {
            return mockBus.systemCalls("Set");
        }

        // Clicks a switch and waits for the change.
        function flip(page, name) {
            const row = find("item-" + name);
            const was = row.checked;
            mouseClick(row);
            tryCompare(row, "checked", !was);
            tryCompare(page.system.busy, "length", 0);
            return row;
        }

        function init() {
            if (!mockBus)
                skip("needs dbus-daemon and python3-dbusmock");
            Theme.reduceMotion = true;
        }

        function cleanupTestCase() {
            if (mockBus)
                mockBus.resetSystem("GB");
        }

        function test_shown() {
            const page = startPage({ i2c: true, serial: "console", vnc: true, autologin: "zoe" });
            verify(find("item-i2c").checked);
            verify(!find("item-spi").checked);
            compare(find("item-serial").value, "Login Console");
            verify(find("item-camera").checked);
            verify(!find("item-ssh").checked);
            verify(find("item-vnc").checked);
            compare(find("item-boot").value, "Desktop");
            // Someone else is logged in automatically: it says who.
            verify(find("item-autologin").checked);
            verify(find("item-autologin").subtitle.includes("zoe"), find("item-autologin").subtitle);
            verify(!page.restartBar.shown);
            compare(page.restartBar.height, 0);
            verify(find("item-i2c").activeFocus);
        }

        function test_interfaces_wait_for_a_restart() {
            const page = startPage();
            const bar = page.restartBar;
            flip(page, "i2c");
            compare(set()[0], ["i2c", true]);
            tryVerify(() => bar.shown && bar.height > 0);
            compare(bar.row.subtitle, "I2C changes when the computer restarts.");
            flip(page, "camera");
            compare(set()[1], ["camera", false]);
            tryCompare(bar.row, "subtitle", "I2C and the camera change when the computer restarts.");
            flip(page, "spi");
            tryCompare(bar.row, "subtitle", "I2C, SPI and the camera change when the computer restarts.");
            // The bar is under the page's settings, not over them.
            compare(page.flickable.height + page.flickable.y + bar.height, page.height);
            // Changed back, there is nothing to wait for.
            flip(page, "i2c");
            flip(page, "camera");
            flip(page, "spi");
            tryVerify(() => !bar.shown && bar.height === 0);
        }

        function test_serial_port() {
            const page = startPage();
            const row = find("item-serial");
            compare(row.value, "Off");
            mouseClick(row);
            const sheet = whenOpen(page.choiceSheet);
            compare(sheet.title, "Serial Port");
            compare(sheet.choices.map(choice => choice.text), ["Off", "On", "Login Console"]);
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Return);
            tryCompare(row, "value", "On");
            compare(set(), [["serial", "port"]]);
            verify(row.activeFocus);
            tryCompare(page.restartBar, "shown", true);
            compare(page.restartBar.row.subtitle, "The serial port changes when the computer restarts.");
        }

        function test_remote_access() {
            const page = startPage();
            const ssh = find("item-ssh");
            verify(!ssh.subtitle.includes("@"));
            flip(page, "ssh");
            compare(set(), [["ssh", true]]);
            // How to get in, and it works at once.
            compare(ssh.subtitle, "ssh " + page.system.userName + "@kitchen.local");
            verify(!page.restartBar.shown);
            const vnc = flip(page, "vnc");
            compare(vnc.subtitle, "At kitchen.local, with a VNC viewer");
        }

        // A new name counts after the restart: until then it is not shown.
        function test_address_with_a_new_name() {
            const page = startPage({ ssh: true });
            page.system.set("hostname", "attic");
            tryCompare(page.system.restartNeeded, "length", 1);
            verify(!find("item-ssh").subtitle.includes("attic"), find("item-ssh").subtitle);
        }

        function test_start_to() {
            const page = startPage();
            const row = find("item-boot");
            mouseClick(row);
            const sheet = whenOpen(page.choiceSheet);
            compare(sheet.title, "Start To");
            compare(sheet.choices.map(choice => choice.text), ["Desktop", "Console"]);
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Return);
            tryCompare(row, "value", "Console");
            compare(set(), [["bootTo", "console"]]);
            // How to come back, as Settings is not there then.
            verify(find("bootGroup").footer.includes("systemctl set-default graphical.target"),
                   find("bootGroup").footer);
            verify(!page.restartBar.shown);
        }

        function test_automatic_login() {
            const page = startPage();
            const row = find("item-autologin");
            verify(!row.checked);
            verify(!find("bootGroup").footer.includes("password"));
            flip(page, "autologin");
            compare(set(), [["autologin", page.system.userName]]);
            verify(find("bootGroup").footer.includes("without a password"), find("bootGroup").footer);
            // Elsewhere on the row: not the second click of a double click.
            mouseClick(row, 40, 10);
            tryCompare(row, "checked", false);
            compare(set()[1], ["autologin", ""]);
        }

        function test_refused() {
            const page = startPage({}, true);
            const row = find("item-spi");
            keyClick(Qt.Key_Tab);
            keyClick(Qt.Key_Space);
            tryVerify(() => page.messageAlert.opened);
            compare(page.messageAlert.title, "Could not change SPI");
            compare(page.messageAlert.message, "Only an administrator can change this.");
            verify(!row.checked);
            keyClick(Qt.Key_Return);
            tryVerify(() => !page.messageAlert.opened);
            verify(row.activeFocus);
            verify(!page.restartBar.shown);
        }

        // The password prompt put away: the switch goes back, and that is all.
        function test_cancelled() {
            const page = startPage();
            mockBus.cancelPrompts();
            const row = find("item-spi");
            keyClick(Qt.Key_Tab);
            keyClick(Qt.Key_Space);
            verify(page.system.busy.includes("spi"));
            tryVerify(() => !page.system.busy.includes("spi"));
            verify(!row.checked);
            verify(row.activeFocus);
            verify(!page.messageAlert.opened);
            verify(!page.restartBar.shown);
        }

        function test_restart_now() {
            const page = startPage();
            flip(page, "i2c");
            const bar = page.restartBar;
            tryVerify(() => bar.shown && bar.height > 0);
            mouseClick(bar.row);
            const alert = page.restartAlert;
            tryVerify(() => alert.opened);
            compare(alert.title, "Restart now?");
            // Not yet.
            keyClick(Qt.Key_Escape);
            tryVerify(() => !alert.opened);
            compare(mockBus.systemCalls("Reboot").length, 0);
            verify(bar.row.activeFocus);
            keyClick(Qt.Key_Space);
            tryVerify(() => alert.opened);
            keyClick(Qt.Key_Return);
            tryVerify(() => mockBus.systemCalls("Reboot").length === 1);
            compare(bar.row.text, "Restarting\u2026");
            verify(!bar.row.enabled);
        }

        function test_restart_refused() {
            const page = startPage();
            mockBus.refuseRestart();
            flip(page, "i2c");
            tryVerify(() => page.restartBar.height > 0);
            mouseClick(page.restartBar.row);
            tryVerify(() => page.restartAlert.opened);
            keyClick(Qt.Key_Return);
            tryVerify(() => page.messageAlert.opened);
            compare(page.messageAlert.title, "Could not restart");
            verify(page.messageAlert.message.includes("Backup"), page.messageAlert.message);
            compare(page.restartBar.row.text, "Restart Now");
        }

        // The keyboard alone, down the page to the bar.
        function test_keyboard() {
            const page = startPage();
            verify(find("item-i2c").activeFocus);
            keyClick(Qt.Key_Space);
            tryVerify(() => page.restartBar.height > 0);
            for (const name of ["spi", "serial", "camera", "ssh", "vnc", "boot", "autologin"]) {
                keyClick(Qt.Key_Tab);
                verify(find("item-" + name).activeFocus, name);
            }
            keyClick(Qt.Key_Tab);
            verify(page.restartBar.row.activeFocus);
            keyClick(Qt.Key_Return);
            tryVerify(() => page.restartAlert.opened);
            keyClick(Qt.Key_Escape);
            tryVerify(() => !page.restartAlert.opened);
            // Enter opens what a tap opens.
            for (const name of ["serial", "boot"]) {
                const row = find("item-" + name);
                row.forceActiveFocus(Qt.TabFocusReason);
                keyClick(Qt.Key_Return);
                tryVerify(() => page.choiceSheet.opened, 5000, name);
                keyClick(Qt.Key_Escape);
                tryVerify(() => !page.choiceSheet.opened, 5000, name);
                verify(row.activeFocus, name);
            }
        }

        // What this version of mfruitos-system or this computer cannot read
        // is there, but cannot be changed.
        function test_unreadable() {
            mockBus.configureSystem({ i2c: true, spi: false, ssh: true }, false);
            const page = start("raspberry-pi");
            tryCompare(page.system, "available", true);
            tryVerify(() => find("item-i2c").enabled);
            for (const name of ["serial", "camera", "vnc", "boot", "autologin"])
                verify(!find("item-" + name).enabled, name);
            compare(find("item-serial").value, "");
        }

        function test_without_the_service() {
            mockBus.removeSystem();
            const page = start("raspberry-pi");
            tryCompare(page.system, "missing", true);
            verify(!find("item-i2c").enabled);
            verify(find("interfacesGroup").footer.includes("is not installed"), find("interfacesGroup").footer);
        }
    }
}
