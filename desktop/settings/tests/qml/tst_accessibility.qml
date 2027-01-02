// The Accessibility page with the mouse and the keyboard, against GNOME's
// settings in memory (mockLook of tst_qml.cpp): each choice is written, shows
// what another program changed, and reaches the theme. And every page with
// the largest text: nothing on top of anything else, or cut off.
import QtQuick
import QtTest
import MFruit
import MFruit.Settings

Item {
    id: root

    width: 760
    height: 1500

    Component {
        id: settings

        SettingsView {
            anchors.fill: parent
            focus: true
        }
    }

    AccessChoices {
        id: choices
    }

    TestCase {
        name: "Accessibility"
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

        function init() {
            mockLook.reset();
            Theme.reduceMotion = false;
        }

        function cleanup() {
            root.width = 760;
            mockLook.reset();
        }

        function test_text_size() {
            start("accessibility");
            const slider = find("textSlider");
            verify(slider.activeFocus);
            compare(slider.value, 1);
            compare(find("textPercent").text, "100%");
            const before = Theme.type.body.pixelSize;
            keyClick(Qt.Key_Right);
            compare(choices.textScale, 1.125);
            compare(Theme.textScale, 1.125);
            verify(Theme.type.body.pixelSize > before);
            compare(find("textPercent").text, "113%");
            // Dragged: shown at once, kept when let go.
            waitForPolish(root.Window.window);
            const y = slider.height / 2;
            mousePress(slider, slider.handle.x + 14, y);
            mouseMove(slider, slider.width / 2, y);
            mouseMove(slider, slider.width - 5, y);
            compare(find("textPercent").text, "150%");
            compare(choices.textScale, 1.125);
            mouseRelease(slider, slider.width - 5, y);
            compare(choices.textScale, 1.5);
            // Another program's change.
            choices.textScale = 1.25;
            tryCompare(slider, "value", 1.25);
            tryCompare(Theme, "textScale", 1.25);
        }

        function test_toggles_data() {
            return [{ tag: "zoom-lens", property: "zoomLens" }, { tag: "contrast", property: "highContrast" },
                    { tag: "motion", property: "reduceMotion" }, { tag: "keyboard", property: "keyboardAlways" }];
        }

        function test_toggles(data) {
            start("accessibility");
            const row = find("item-" + data.tag);
            verify(!row.checked);
            mouseClick(row);
            compare(choices[data.property], true);
            verify(row.checked);
            row.forceActiveFocus();
            keyClick(Qt.Key_Space);
            compare(choices[data.property], false);
            verify(!row.checked);
            choices[data.property] = true;
            tryCompare(row, "checked", true);
        }

        function test_theme_follows() {
            start("accessibility");
            verify(!Theme.highContrast);
            const label = Theme.color.secondaryLabel;
            choices.highContrast = true;
            tryCompare(Theme, "highContrast", true);
            verify(Theme.color.secondaryLabel !== label);
            choices.reduceMotion = true;
            tryCompare(Theme, "reduceMotion", true);
            choices.highContrast = false;
            choices.reduceMotion = false;
            tryCompare(Theme, "highContrast", false);
            tryCompare(Theme, "reduceMotion", false);
        }

        function test_pointer() {
            start("accessibility");
            verify(find("pointer-24").checked);
            mouseClick(find("pointer-48"));
            compare(choices.pointerSize, 48);
            verify(find("pointer-48").checked && !find("pointer-24").checked);
            find("pointer-48").forceActiveFocus();
            keyClick(Qt.Key_Right);
            keyClick(Qt.Key_Return);
            compare(choices.pointerSize, 72);
        }

        function test_search_and_command_line() {
            const page = start("accessibility/contrast");
            compare(page.pageId, "accessibility");
            tryCompare(page, "highlightedItem", "contrast");
        }

        // A value with no room beside its title goes under it, whole.
        function test_long_value_goes_under() {
            mockComputer.reset();
            const page = start("about");
            page.computer.root = mockComputer.root;
            const row = find("item-model");
            tryCompare(row, "value", "Raspberry Pi 4 Model B Rev 1.5");
            verify(!row.stacked);
            choices.textScale = 1.5;
            // On one line or on more, as wide as the font is.
            for (const width of [400, 300]) {
                root.width = width;
                tryCompare(row, "stacked", true);
                const under = findChild(row, "valueUnder");
                tryVerify(() => under.visible && under.height > 0 && !under.truncated
                                && under.y >= under.font.pixelSize
                                && under.mapToItem(row, 0, under.height).y <= row.height,
                          5000, "at " + width);
                compare(under.text, row.value);
            }
        }

        // Texts that show, below an item, with where they are.
        function texts(item, found) {
            if (!item.visible || item.opacity === 0)
                return found;
            if (item instanceof Text && item.text !== "")
                found.push(item);
            for (const child of item.children)
                texts(child, found);
            return found;
        }

        function test_largest_text_data() {
            const pages = ["wifi", "bluetooth", "general", "about", "software-update", "storage", "startup-apps", "datetime",
                           "accessibility", "appearance", "desktop-dock", "display", "keyboard", "lock-screen", "notifications", "sound", "raspberry-pi"];
            const rows = [];
            for (const page of pages) {
                rows.push({ tag: page + ", narrow", page: page, width: 400 });
                rows.push({ tag: page + ", wide", page: page, width: 960 });
            }
            return rows;
        }

        function test_largest_text(data) {
            choices.textScale = 1.5;
            root.width = data.width;
            start(data.page);
            wait(50);
            const all = texts(view.topPage, []);
            if (data.width >= 720)
                texts(view.rootPage, all);
            verify(all.length > 2);
            const seen = all.map(text => {
                const at = text.mapToItem(view, 0, 0);
                return { text: text.text, x: at.x, y: at.y, right: at.x + Math.min(text.width, text.contentWidth),
                         bottom: at.y + Math.min(text.height, text.contentHeight), item: text };
            });
            for (const one of seen) {
                verify(one.right <= view.width + 1, one.text + " ends at " + one.right);
                // No taller than its place.
                verify(one.item.contentHeight <= one.item.height + 1, one.text + " is cut off");
                if (one.item.elide === Text.ElideRight && one.item.truncated)
                    verify(one.item.width > 60, one.text + " has only " + one.item.width);
                for (const other of seen) {
                    if (other === one)
                        continue;
                    const across = Math.min(one.right, other.right) - Math.max(one.x, other.x);
                    const down = Math.min(one.bottom, other.bottom) - Math.max(one.y, other.y);
                    verify(across <= 2 || down <= 4, "\"" + one.text + "\" is on \"" + other.text + "\"");
                }
            }
        }
    }
}
