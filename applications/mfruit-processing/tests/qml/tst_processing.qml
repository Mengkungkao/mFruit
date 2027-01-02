// Processing's window with the keyboard and the mouse: the figures, the list,
// the search, the details, and quitting an app.
import QtQuick
import QtTest
import MFruit
import MFruit.Processing

Item {
    id: root

    width: 1000
    height: 760

    Component {
        id: processingView

        ProcessingView {
            anchors.fill: parent
            focus: true
        }
    }

    Component {
        id: spy

        SignalSpy {
        }
    }

    TestCase {
        name: "Processing"
        when: windowShown

        property ProcessingView view: null

        function initTestCase() {
            if (testProcessing === null)
                skip("needs dbus-daemon");
        }

        function init() {
            Theme.reduceMotion = true;
            Theme.textScale = 1;
            // Not on the list, where the test before left it.
            mouseMove(root, 5, 5);
            root.width = 1000;
            root.height = 760;
            systemd.reset();
            core.reset();
            windows.reset();
            core.addApp("chromium.desktop", "Chromium");
            core.addApp("org.thonny.Thonny.desktop", "Thonny");
            core.addApp("vlc.desktop", "VLC");
            testProcessing.reset();
            testProcessing.setLook(false, "orange");
            testProcessing.setTemperature(52);
            testProcessing.addApp(10, "chromium", "chromium", 300);
            testProcessing.addApp(11, "chromium", "chromium", 200);
            testProcessing.addApp(20, "org.thonny.Thonny", "python3", 80);
            testProcessing.addApp(30, "vlc", "vlc", 60);
            testProcessing.addService(40, "wpa_supplicant.service", "wpa_supplicant", 6);
        }

        function cleanup() {
            if (view !== null)
                view.destroy();
            view = null;
        }

        function open() {
            view = processingView.createObject(root, { activity: testProcessing.make() });
            verify(view !== null);
            view.activity.watching = true;
            tryVerify(() => view.activity.ready);
            tryCompare(view.rows, "count", 3);
            // The lines come with the next picture.
            tryVerify(() => rowItem("VLC") !== null);
            return view;
        }
        function find(name) {
            const found = findChild(view, name);
            verify(found !== null, "no " + name);
            return found;
        }
        function names() {
            const all = [];
            for (let row = 0; row < view.rows.count; ++row)
                all.push(view.rows.data(view.rows.index(row, 0), Qt.DisplayRole));
            return all.join(" ");
        }
        function rowItem(name) {
            const list = find("list");
            for (let row = 0; row < list.count; ++row) {
                const item = list.itemAtIndex(row);
                if (item !== null && item.text === name)
                    return item;
            }
            return null;
        }
        function click(item) {
            tryCompare(item, "visible", true);
            waitForRendering(view, 100);
            mouseClick(item, item.width / 2, item.height / 2);
        }
        // What the on-screen keyboard leaves of the Whisplay HAT Plus: the
        // search field, in sight, and what it finds.
        function test_over_the_keyboard_data() {
            return [{ tag: "lying", width: 640, height: 228 }, { tag: "upright", width: 480, height: 380 }];
        }
        function test_over_the_keyboard(data) {
            open();
            root.width = data.width;
            root.height = data.height;
            const field = find("search"), list = find("list");
            tryVerify(() => field.mapToItem(root, 0, 0).y >= 0
                            && field.mapToItem(root, 0, field.height).y <= data.height / 2);
            verify(!find("processor").visible);
            verify(list.height >= 100, "the list is " + list.height + " high");
            field.forceActiveFocus();
            field.text = "vlc";
            tryCompare(view.rows, "count", 1);
            tryVerify(() => rowItem("VLC") !== null);
            // And without it, all of it again.
            root.height = 608;
            const figure = find("processor");
            tryVerify(() => figure.visible && figure.mapToItem(root, 0, 0).y > 0
                            && field.mapToItem(root, 0, 0).y >= figure.mapToItem(root, 0, figure.height).y);
        }

        function openDetails(name) {
            tryVerify(() => rowItem(name) !== null);
            click(rowItem(name));
            tryCompare(find("sheet"), "opened", true);
            compare(view.activity.chosen.name, name);
        }
        // The button with these words in an alert.
        function choose(alert, words) {
            const index = alert.buttons.findIndex(b => b.text === words);
            verify(index >= 0, words);
            tryCompare(alert, "opened", true);
            alert.choose(index);
        }

        function test_a_line_for_each_app() {
            open();
            // The one with the most memory first, as none works.
            compare(names(), "Chromium Thonny VLC");
            const chromium = rowItem("Chromium");
            compare(chromium.who, "You");
            compare(chromium.memoryText, "500 MB");
            compare(chromium.cpuText, "0%");
            verify(!chromium.busy);
        }

        function test_the_busiest_comes_first() {
            open();
            testProcessing.work(30, 40);
            testProcessing.tick(45);
            tryVerify(() => names() === "VLC Chromium Thonny");
            tryVerify(() => rowItem("VLC") !== null && rowItem("VLC").busy);
        }

        function test_the_figures() {
            open();
            const processor = find("processor");
            compare(findChild(processor, "note").text, "4 cores");
            const memory = find("memory");
            compare(findChild(memory, "value").text, "958 MB");
            compare(findChild(memory, "note").text, "of 3.8 GB");
            compare(findChild(find("network"), "value").text, "\u2193 0 KB/s");
            const temperature = find("temperature");
            compare(findChild(temperature, "value").text, "52 \u00b0C");
            compare(findChild(temperature, "value").color, Theme.color.label);
            testProcessing.setTemperature(84);
            tryCompare(findChild(temperature, "note"), "text", "Hot");
            compare(findChild(temperature, "value").color, Theme.color.danger);
            // All in one row, and as wide as each other.
            compare(processor.y, temperature.y);
            compare(processor.width, temperature.width);
        }

        function test_the_line_says_what_was_under_the_pointer() {
            open();
            const tile = find("memory");
            const graph = findChild(tile, "graph");
            tryVerify(() => graph.points.length >= 5);
            // The newest is at the right edge.
            compare(graph.points[graph.points.length - 1].x, graph.width);
            mouseMove(tile, graph.x + graph.width - 2 * graph.step, 80);
            tryCompare(tile, "marked", 2);
            compare(findChild(tile, "note").text, "25%, 4 s ago");
            verify(findChild(graph, "dot").visible);
            mouseMove(tile, graph.x + graph.width, 80);
            tryCompare(tile, "marked", 0);
            compare(findChild(tile, "note").text, "25% now");
            // Where there is nothing yet.
            mouseMove(tile, graph.x + 1, 80);
            tryCompare(tile, "marked", -1);
            mouseMove(root, 5, 5);
            tryCompare(findChild(tile, "note"), "text", "of 3.8 GB");
        }

        function test_everything() {
            open();
            const segments = find("segments");
            mouseClick(segments, segments.width * 0.75, segments.height / 2);
            compare(segments.currentIndex, 1);
            tryVerify(() => names() === "Chromium Thonny VLC Wi-Fi");
            tryVerify(() => rowItem("Wi-Fi") !== null);
            compare(rowItem("Wi-Fi").who, "System");
            mouseClick(segments, segments.width * 0.25, segments.height / 2);
            tryVerify(() => names() === "Chromium Thonny VLC");
        }

        function test_a_heading_orders_the_list() {
            open();
            const byName = find("byName");
            const byMemory = find("byMemory");
            verify(find("byProcessor").ordered);
            click(byMemory);
            compare(names(), "Chromium Thonny VLC");
            verify(byMemory.ordered && byMemory.descending);
            click(byMemory);
            compare(names(), "VLC Thonny Chromium");
            verify(!byMemory.descending);
            click(byName);
            compare(names(), "Chromium Thonny VLC");
            verify(byName.ordered && !byMemory.ordered);
            // The figures are under their headings.
            const row = rowItem("Chromium");
            const memory = byMemory.mapToItem(root, byMemory.width, 0).x;
            const line = row.mapToItem(root, row.width - row.rightPadding, 0).x;
            compare(memory, line);
        }

        function test_search_with_the_keyboard() {
            open();
            const field = find("search");
            const list = find("list");
            tryVerify(() => list.activeFocus);
            // A letter goes into the field.
            keyClick("v");
            verify(field.activeFocus);
            compare(field.text, "v");
            keyClick("l");
            tryVerify(() => names() === "VLC");
            // Enter opens the first.
            keyClick(Qt.Key_Return);
            tryCompare(find("sheet"), "opened", true);
            compare(view.activity.chosen.name, "VLC");
            keyClick(Qt.Key_Escape);
            tryCompare(find("sheet"), "opened", false);
            keyClick(Qt.Key_F, Qt.ControlModifier);
            verify(field.activeFocus);
            keyClick(Qt.Key_Escape);
            compare(field.text, "");
            verify(list.activeFocus);
            compare(view.rows.count, 3);
            // Down goes from the field to the list.
            keyClick(Qt.Key_F, Qt.ControlModifier);
            keyClick(Qt.Key_Down);
            verify(list.activeFocus);
            compare(list.currentIndex, 0);
        }

        function test_nothing_found() {
            open();
            const field = find("search");
            field.text = "wi-fi";
            const nothing = find("nothing");
            tryCompare(nothing, "visible", true);
            const button = find("lookInEverything");
            compare(button.text, "Show 1 in Everything");
            click(button);
            tryVerify(() => names() === "Wi-Fi");
            verify(!nothing.visible);
            compare(find("segments").currentIndex, 1);
            field.text = "zzz";
            tryCompare(nothing, "visible", true);
            verify(!button.visible);
        }

        // With Settings' largest text everything still has its room.
        function test_larger_text_data() {
            return [{ tag: "wide", w: 1000 }, { tag: "narrow", w: 560 }];
        }
        function test_larger_text(data) {
            root.width = data.w;
            open();
            // The view itself sets the one that was chosen.
            Theme.textScale = 1.5;
            waitForRendering(view, 200);
            for (const name of ["processor", "memory", "network", "temperature"]) {
                const value = findChild(find(name), "value");
                verify(value.y + value.height <= find(name).height, name);
            }
            const row = rowItem("Chromium");
            verify(row.contentItem.childrenRect.height <= row.height, "a row of " + row.height);
            const memory = find("byMemory");
            const processor = find("byProcessor");
            verify(processor.x + processor.width <= memory.x, "the headings");
            openDetails("Chromium");
            const running = find("detailsRunning");
            const processes = find("detailsProcesses");
            verify(running.mapToItem(view, 0, running.height).y <= processes.mapToItem(view, 0, 0).y - 36, "the details");
            tryVerify(() => processes.itemAtIndex(0) !== null);
            verify(processes.itemAtIndex(0).childrenRect.height <= processes.itemAtIndex(0).height, "a process");
        }

        function test_keys_open_the_details() {
            open();
            const list = find("list");
            tryVerify(() => list.activeFocus);
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Down);
            compare(list.currentIndex, 1);
            verify(list.currentItem.current);
            keyClick(Qt.Key_Return);
            tryCompare(find("sheet"), "opened", true);
            compare(view.activity.chosen.name, "Thonny");
            // The chosen line stays the chosen one when it moves.
            keyClick(Qt.Key_Escape);
            tryVerify(() => list.activeFocus);
            testProcessing.work(20, 30);
            testProcessing.tick(30);
            tryVerify(() => names() === "Thonny Chromium VLC");
            compare(list.currentIndex, 0);
        }

        function test_the_details() {
            open();
            openDetails("Chromium");
            // Drawn as in the list, which needs no graphics chip.
            verify(find("detailsIcon").shaped);
            compare(find("detailsWho").text, "Opened by you");
            compare(find("detailsRunning").text, "Running for 16 minutes");
            compare(find("detailsMemory").text, "500 MB");
            compare(find("detailsProcesses").count, 2);
            verify(!find("detailsNote").visible);
            tryCompare(find("quit"), "visible", true);
            tryCompare(find("forceQuit"), "visible", true);
        }

        function test_the_systems_cannot_be_quit() {
            open();
            view.rows.everything = true;
            tryVerify(() => rowItem("Wi-Fi") !== null);
            openDetails("Wi-Fi");
            compare(find("detailsWho").text, "Opened by the system");
            compare(find("detailsNote").text, "This belongs to the system and cannot be quit here.");
            verify(!find("quit").visible);
            verify(!find("forceQuit").visible);
        }

        function test_quit_closes_its_window() {
            windows.add(4, "vlc", "A film");
            open();
            openDetails("VLC");
            click(find("quit"));
            compare(windows.closed().length, 1);
            compare(windows.closed()[0], 4);
            verify(!find("quitAlert").opened);
            verify(find("detailsNote").text.startsWith("VLC was asked to quit."));
            // It ends, and so does its sheet.
            testProcessing.end(30);
            tryCompare(find("sheet"), "opened", false);
            tryVerify(() => names() === "Chromium Thonny");
            verify(find("list").activeFocus);
            compare(systemd.killed().length, 0);
        }

        // Down, Return, Return.
        function test_quit_with_the_keyboard() {
            windows.add(4, "chromium", "A page");
            open();
            tryVerify(() => find("list").activeFocus);
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Return);
            tryCompare(find("sheet"), "opened", true);
            compare(view.activity.chosen.name, "Chromium");
            tryVerify(() => find("quit").activeFocus);
            keyClick(Qt.Key_Return);
            compare(windows.closed().length, 1);
        }

        function test_without_a_window_it_asks_first() {
            open();
            openDetails("VLC");
            click(find("quit"));
            const alert = find("quitAlert");
            tryCompare(alert, "opened", true);
            compare(alert.title, "Quit \u201cVLC\u201d?");
            compare(systemd.killed().length, 0);
            choose(alert, "Cancel");
            wait(100);
            compare(systemd.killed().length, 0);
            verify(find("sheet").opened);
            click(find("quit"));
            choose(alert, "Quit");
            tryVerify(() => systemd.killed().length === 1);
            compare(systemd.killed()[0], "app-mfruit-vlc-1f.scope all 15");
        }

        function test_force_quit_asks_first() {
            windows.add(4, "vlc", "A film");
            open();
            openDetails("VLC");
            click(find("forceQuit"));
            const alert = find("forceAlert");
            tryCompare(alert, "opened", true);
            compare(alert.title, "Force \u201cVLC\u201d to quit?");
            keyClick(Qt.Key_Escape);
            tryCompare(alert, "opened", false);
            wait(100);
            compare(systemd.killed().length, 0);
            click(find("forceQuit"));
            choose(alert, "Force Quit");
            tryVerify(() => systemd.killed().length === 1);
            compare(systemd.killed()[0], "app-mfruit-vlc-1f.scope all 9");
            compare(windows.closed().length, 0);
        }

        function test_says_when_it_could_not() {
            systemd.refuse("Access denied");
            open();
            openDetails("VLC");
            click(find("forceQuit"));
            choose(find("forceAlert"), "Force Quit");
            const alert = find("failedAlert");
            tryCompare(alert, "opened", true);
            compare(alert.title, "\u201cVLC\u201d could not be quit");
            compare(alert.message, "Access denied");
            keyClick(Qt.Key_Return);
            tryCompare(alert, "opened", false);
        }

        // It ends by itself while the question is there.
        function test_the_question_goes_when_the_app_ends() {
            open();
            openDetails("VLC");
            click(find("forceQuit"));
            tryCompare(find("forceAlert"), "opened", true);
            testProcessing.end(30);
            tryCompare(find("forceAlert"), "opened", false);
            tryCompare(find("sheet"), "opened", false);
            compare(systemd.killed().length, 0);
        }

        function test_rows_wait_for_the_pointer() {
            open();
            const row = rowItem("VLC");
            mouseMove(row, 100, 10);
            mouseMove(row, 104, 12);
            tryCompare(view.rows, "steady", true);
            testProcessing.work(30, 40);
            testProcessing.tick(40);
            tryVerify(() => rowItem("VLC").busy);
            compare(names(), "Chromium Thonny VLC");
            // Not between two moves either.
            const dropped = createTemporaryObject(spy, root, { target: view.rows, signalName: "steadyChanged" });
            mouseMove(row, 110, 14);
            mouseMove(row, 120, 16);
            wait(200);
            compare(dropped.count, 0);
            compare(names(), "Chromium Thonny VLC");
            mouseMove(root, 5, 5);
            tryCompare(view.rows, "steady", false);
            testProcessing.work(30, 40);
            testProcessing.tick(40);
            tryVerify(() => names() === "VLC Chromium Thonny");
        }

        // It only lies there: the list goes on.
        function test_a_pointer_at_rest_does_not_stop_the_list() {
            open();
            view.pause = 150;
            const row = rowItem("Thonny");
            mouseMove(row, 100, 10);
            mouseMove(row, 104, 12);
            tryCompare(view.rows, "steady", true);
            tryCompare(view.rows, "steady", false, 1000);
            testProcessing.work(30, 40);
            testProcessing.tick(40);
            tryVerify(() => names() === "VLC Chromium Thonny");
            wait(200);
            verify(!view.rows.steady);
        }

        function test_narrow_and_low() {
            open();
            const processor = find("processor");
            const network = find("network");
            compare(processor.y, network.y);
            root.width = 380;
            tryVerify(() => network.y > processor.y);
            verify(!find("byWho").visible);
            tryVerify(() => rowItem("VLC") !== null && findChild(rowItem("VLC"), "whoBelow").visible);
            verify(!findChild(processor, "graph").visible);
            const segments = find("segments");
            const field = find("search");
            compare(segments.width, field.width);
            verify(field.mapToItem(root, 0, 0).y >= segments.mapToItem(root, 0, segments.height).y);
            root.width = 1000;
            root.height = 480;
            tryVerify(() => !findChild(processor, "graph").visible && find("byWho").visible);
            verify(find("list").height > 150, find("list").height);
        }

        function test_without_a_sensor() {
            testProcessing.reset();
            testProcessing.addApp(10, "chromium", "chromium", 300);
            testProcessing.addApp(20, "org.thonny.Thonny", "python3", 80);
            testProcessing.addApp(30, "vlc", "vlc", 60);
            open();
            verify(!find("temperature").visible);
            // The three share the width.
            const network = find("network");
            tryVerify(() => Math.abs(network.x + network.width - network.parent.width) < 1);
        }

        function test_follows_the_desktops_look() {
            testProcessing.setLook(true, "teal");
            open();
            tryCompare(Theme, "dark", true);
            compare(Theme.accent, "teal");
            testProcessing.setLook(false, "blue");
            tryCompare(Theme, "dark", false);
            compare(Theme.accent, "blue");
        }
    }
}
