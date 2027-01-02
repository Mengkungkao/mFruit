// The Desktop & Dock page with the mouse and the keyboard, against the
// settings in memory (mockLook of tst_qml.cpp). There is no shell to ask.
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

    DeskChoices {
        id: choices
    }

    TestCase {
        name: "DesktopDock"
        when: windowShown

        property SettingsView view: null

        function find(name, parent) {
            const found = findChild(parent ?? view, name);
            verify(found !== null, "no " + name);
            return found;
        }

        function start(path) {
            view = createTemporaryObject(settings, root, { startPath: path ?? "desktop-dock" });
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

        // The dock follows while the slider is still held.
        function test_sizeFollowsTheSlider() {
            start();
            const slider = find("item-dock-size").slider;
            const y = slider.height / 2;
            const at = step => slider.leftPadding + slider.handle.width / 2
                               + step / 6 * (slider.availableWidth - slider.handle.width);
            mousePress(slider, at(3), y);
            mouseMove(slider, at(4), y, -1, Qt.LeftButton);
            mouseMove(slider, at(6), y, -1, Qt.LeftButton);
            compare(choices.dockSize, 1.5);
            mouseMove(slider, at(0), y, -1, Qt.LeftButton);
            compare(choices.dockSize, 0.7);
            mouseRelease(slider, at(0), y);
            compare(choices.dockSize, 0.7);
            // As another program sets it.
            choices.dockSize = 1;
            tryCompare(slider, "value", 3);
        }

        function test_growWithTheKeyboard() {
            start();
            const row = find("item-dock-grow");
            row.slider.forceActiveFocus(Qt.TabFocusReason);
            keyClick(Qt.Key_Left);
            compare(choices.magnification, 1.25);
            keyClick(Qt.Key_Left);
            compare(choices.magnification, 1);
            keyClick(Qt.Key_Left);
            compare(choices.magnification, 1);
        }

        function test_choices_data() {
            return [
                { tag: "place", row: "item-dock-place", setting: "withWindows", from: "Behind Windows", to: "Always Visible", value: "visible" },
                { tag: "hidden", row: "item-dock-place", setting: "withWindows", from: "Behind Windows", to: "Hidden", value: "hidden" },
                { tag: "icons", row: "item-home-icons", setting: "homeIconSize", from: "Medium", to: "Large", value: "large" },
                { tag: "click", row: "item-title-click", setting: "doubleClick", from: "Full Screen", to: "Minimise", value: "minimise" },
                { tag: "no click", row: "item-title-click", setting: "doubleClick", from: "Full Screen", to: "Nothing", value: "nothing" }
            ];
        }

        function test_choices(data) {
            const page = start();
            const row = find(data.row);
            compare(row.value, data.from);
            mouseClick(row);
            choose(page, data.to);
            compare(choices[data.setting], data.value);
            tryCompare(row, "value", data.to);
            tryCompare(row, "activeFocus", true);
        }

        function test_switches_data() {
            return [{ tag: "running apps", row: "item-dock-running", setting: "runningApps" },
                    { tag: "split", row: "item-edge-split", setting: "edgeSplit" }];
        }

        function test_switches(data) {
            start();
            const row = find(data.row);
            compare(row.checked, true);
            mouseClick(row);
            tryCompare(choices, data.setting, false);
            choices[data.setting] = true;
            tryCompare(row, "checked", true);
        }

        // Asked first; then the choices are as they came, and that the shell
        // did not answer is said.
        function test_resets_data() {
            return [{ tag: "dock", row: "item-dock-reset", alert: "dockAlert" },
                    { tag: "home", row: "item-home-reset", alert: "homeAlert" }];
        }

        function test_resets(data) {
            const page = start();
            choices.dockSize = 1.5;
            choices.homeIconSize = "large";
            const alert = page[data.alert];
            mouseClick(find("actionButton", find(data.row)));
            tryCompare(alert, "opened", true);
            keyClick(Qt.Key_Escape);
            tryCompare(alert, "opened", false);
            compare(choices.dockSize, 1.5);
            compare(choices.homeIconSize, "large");
            mouseClick(find("actionButton", find(data.row)));
            tryCompare(alert, "opened", true);
            alert.clicked(1);
            alert.close();
            compare(choices.dockSize, data.tag === "dock" ? 1 : 1.5);
            compare(choices.homeIconSize, data.tag === "home" ? "medium" : "large");
            tryCompare(page.messageAlert, "opened", true);
            verify(page.messageAlert.message !== "");
        }

        function test_searchFindsIt() {
            const page = start("desktop-dock/edge-split");
            tryCompare(page, "highlightedItem", "edge-split");
            verify(page.choices.available);
        }

        // On a screen as narrow as the Whisplay HAT's nothing is cut off.
        function test_narrow() {
            root.width = 480;
            start();
            for (const name of ["item-dock-size", "item-dock-place", "item-dock-reset", "item-title-click", "item-edge-split"]) {
                const row = find(name);
                const x = row.mapToItem(root, 0, 0).x;
                verify(x >= 0 && x + row.width <= 480, name);
            }
        }
    }
}
