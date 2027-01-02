// The Keyboard & Mouse page with the mouse and the keyboard, against GNOME's
// settings in memory (mockLook of tst_qml.cpp) and a stand-in for
// mfruitos-system (mockBus), which has the login screen's layout.
import QtQuick
import QtTest
import MFruit
import MFruit.Settings

Item {
    id: root

    width: 760
    height: 1900

    Component {
        id: settings

        SettingsView {
            anchors.fill: parent
            focus: true
        }
    }

    InputChoices {
        id: choices
    }

    TestCase {
        name: "Keyboard"
        when: windowShown

        property SettingsView view: null

        function find(name, parent) {
            const found = findChild(parent ?? view, name);
            verify(found !== null, "no " + name);
            return found;
        }

        function start(path) {
            view = createTemporaryObject(settings, root, { startPath: path ?? "keyboard" });
            verify(view !== null);
            tryCompare(view, "settled", true);
            waitForPolish(root.Window.window);
            return view.topPage;
        }

        // The page, once mfruitos-system said the login screen's layout.
        function startPage(layout, deny) {
            mockBus.configureSystem({ keyboardLayout: layout }, deny ?? false);
            const page = start();
            tryCompare(page, "loginLayout", layout);
            waitForPolish(root.Window.window);
            return page;
        }

        function type(text) {
            for (const letter of text)
                keyClick(letter);
        }

        function init() {
            mockLook.reset();
            mockAccount.connectTrackpad(false);
        }

        function cleanup() {
            root.width = 760;
            mockLook.reset();
            mockAccount.connectTrackpad(false);
        }

        function test_sliders_data() {
            return [{ tag: "pointer-speed", property: "pointerSpeed", first: 0, next: 0.2, last: 1 },
                    { tag: "scroll-speed", property: "scrollSpeed", first: 1, next: 1.5, last: 3 },
                    { tag: "double-click", property: "doubleClick", first: 400, next: 320, last: 160 },
                    { tag: "key-repeat", property: "repeatInterval", first: 30, next: 22, last: 15 },
                    { tag: "repeat-delay", property: "repeatDelay", first: 500, next: 350, last: 180 }];
        }

        function test_sliders(data) {
            start();
            const row = find("item-" + data.tag);
            const slider = row.slider;
            fuzzyCompare(row.steps[slider.value], data.first, 0.001);
            slider.forceActiveFocus();
            keyClick(Qt.Key_Right);
            fuzzyCompare(choices[data.property], data.next, 0.001);
            // Dragged to the end: only once it is let go.
            const y = slider.height / 2;
            mousePress(slider, slider.handle.x + 14, y);
            mouseMove(slider, slider.width - 30, y);
            mouseMove(slider, slider.width - 1, y);
            fuzzyCompare(choices[data.property], data.next, 0.001);
            mouseRelease(slider, slider.width - 1, y);
            fuzzyCompare(choices[data.property], data.last, 0.001);
            // Another program's change, one between two steps.
            choices[data.property] = data.first * 0.99;
            tryVerify(() => Math.abs(row.steps[Math.round(slider.value)] - data.first) < 0.001);
            fuzzyCompare(choices[data.property], data.first * 0.99, 1);
            // Alt+Left goes back, and moves nothing.
            const before = choices[data.property];
            keyClick(Qt.Key_Left, Qt.AltModifier);
            compare(choices[data.property], before);
        }

        function test_toggles_data() {
            return [{ tag: "item-natural-scroll", property: "naturalScroll", first: false },
                    { tag: "item-swap-control", property: "swapControl", first: false },
                    { tag: "item-tap-to-click", property: "tapToClick", first: true },
                    { tag: "trackpadNaturalScroll", property: "touchpadNaturalScroll", first: true }];
        }

        function test_toggles(data) {
            mockAccount.connectTrackpad(true);
            start();
            const row = find(data.tag);
            tryCompare(row, "visible", true);
            compare(row.checked, data.first);
            mouseClick(row);
            compare(choices[data.property], !data.first);
            compare(row.checked, !data.first);
            choices[data.property] = data.first;
            tryCompare(row, "checked", data.first);
        }

        // Its settings are there only with one connected.
        function test_trackpad_comes_and_goes() {
            const page = start();
            verify(!find("trackpadGroup").visible);
            mockAccount.connectTrackpad(true);
            tryCompare(find("trackpadGroup"), "visible", true);
            verify(!page.devices.connected);
            mockAccount.connectTrackpad(false);
            tryCompare(find("trackpadGroup"), "visible", false);
        }

        function test_main_button() {
            const page = start();
            const row = find("item-main-button");
            compare(row.value, "Left");
            mouseClick(row);
            tryCompare(page.choiceSheet, "opened", true);
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Return);
            tryCompare(page.choiceSheet, "opened", false);
            compare(choices.leftHanded, true);
            compare(row.value, "Right");
            verify(row.activeFocus);
        }

        function test_caps_lock() {
            const page = start();
            const row = find("item-caps-lock");
            compare(row.value, "Caps Lock");
            const found = ["Control", "Escape", "No Action"];
            for (let i = 0; i < 3; ++i) {
                row.forceActiveFocus();
                keyClick(Qt.Key_Return);
                tryCompare(page.choiceSheet, "opened", true);
                keyClick(Qt.Key_Down);
                keyClick(Qt.Key_Return);
                compare(choices.capsLock, ["control", "escape", "none"][i]);
                compare(row.value, found[i]);
            }
        }

        // The place to try a double-click goes by the speed chosen.
        function test_try_double_click() {
            start();
            const row = find("item-try-double-click");
            choices.doubleClick = 900;
            mouseClick(row);
            compare(row.value, "");
            mouseClick(row);
            compare(row.value, "Double-click");
            // The third is the first of two more.
            mouseClick(row);
            compare(row.value, "");
            choices.doubleClick = 160;
            mouseClick(row);
            wait(300);
            mouseClick(row);
            compare(row.value, "Too slow");
            tryCompare(row, "value", "", 4000);
        }

        function test_layout() {
            const page = startPage("us");
            const row = find("item-layout");
            compare(row.value, page.layouts.name("us"));
            verify(!find("loginLayout").visible);
            mouseClick(row);
            tryCompare(page.layoutSheet, "opened", true);
            // The list has the keyboard, and typing goes to the search field.
            const search = find("layoutSearch");
            verify(!search.activeFocus);
            tryVerify(() => find("layoutList").activeFocus);
            tryVerify(() => findChild(page.layoutSheet, "layout-us") !== null);
            verify(find("layout-us", page.layoutSheet).checked);
            type("german dvorak");
            verify(search.activeFocus);
            verify(find("layoutList").count >= 1);
            keyClick(Qt.Key_Return);
            tryCompare(page.layoutSheet, "opened", false);
            compare(choices.layout, "de+dvorak");
            compare(row.value, page.layouts.name("de+dvorak"));
            // And the login screen's.
            tryCompare(page, "loginLayout", "de+dvorak");
            const asked = mockBus.systemCalls("Set");
            compare(asked.length, 1);
            compare(asked[0][0], "keyboardLayout");
            compare(asked[0][1], "de+dvorak");
            verify(!find("loginLayout").visible);
            verify(row.activeFocus);
        }

        // Refused, the desktop has it and the login screen does not: the page
        // says so, and it can be tried again.
        function test_layout_refused_for_login() {
            const page = startPage("us", true);
            mouseClick(find("item-layout"));
            tryCompare(page.layoutSheet, "opened", true);
            page.layoutSheet.choose("fr");
            compare(choices.layout, "fr");
            tryCompare(page.messageAlert, "opened", true);
            compare(page.messageAlert.message, "Only an administrator can change this.");
            keyClick(Qt.Key_Return);
            tryCompare(page.messageAlert, "opened", false);
            compare(choices.layout, "fr");
            tryCompare(find("loginLayout"), "visible", true);
            verify(find("layoutGroup").footer.includes("The login screen uses " + page.layouts.name("us")));
            const asked = mockBus.systemCalls("Set").length;
            waitForPolish(root.Window.window);
            mouseClick(find("loginLayout").button);
            tryVerify(() => mockBus.systemCalls("Set").length === asked + 1);
        }

        // A password with the letters a to z could not be typed with it.
        function test_layout_without_latin_letters() {
            const page = startPage("us");
            mouseClick(find("item-layout"));
            tryCompare(page.layoutSheet, "opened", true);
            page.layoutSheet.choose("ru");
            compare(choices.layout, "ru");
            wait(100);
            compare(mockBus.systemCalls("Set").length, 0);
            compare(page.loginLayout, "us");
            verify(!find("loginLayout").visible);
            const footer = find("layoutGroup").footer;
            verify(footer.startsWith("Hold Super and press Space"), footer);
            verify(footer.includes("The login screen uses"), footer);
        }

        // Without mfruitos-system the desktop's own still changes.
        function test_layout_without_the_service() {
            mockBus.removeSystem();
            const page = start();
            tryCompare(page.system, "missing", true);
            mouseClick(find("item-layout"));
            tryCompare(page.layoutSheet, "opened", true);
            page.layoutSheet.choose("fr");
            compare(choices.layout, "fr");
            verify(!find("loginLayout").visible);
            verify(!page.messageAlert.opened);
        }

        // A tap on the field, and only that, is what brings up the on-screen
        // keyboard; what is typed shows.
        function test_try_keyboard() {
            start();
            const field = find("tryField");
            verify(!field.activeFocus);
            mouseClick(field);
            verify(field.activeFocus);
            type("hello");
            compare(field.text, "hello");
        }

        function test_restore_defaults() {
            const page = start();
            const button = find("restoreDefaults").button;
            verify(!button.enabled);
            choices.pointerSpeed = 0.6;
            choices.capsLock = "escape";
            choices.layout = "fr";
            tryCompare(button, "enabled", true);
            mouseClick(button);
            compare(choices.pointerSpeed, 0);
            compare(choices.capsLock, "caps");
            compare(choices.layout, "fr");
            verify(!button.enabled);
            compare(find("item-caps-lock").value, "Caps Lock");
        }

        function test_search_and_command_line() {
            const page = start("keyboard/caps-lock");
            compare(page.pageId, "keyboard");
            tryCompare(page, "highlightedItem", "caps-lock");
        }
    }
}
