// An app dragged from the home screen into the dock, with the two joined as
// Main.qml joins them: the dock says where it is, the home screen whether
// the app is over it, and the dock makes room. Making room must not change
// whether the app is over the dock: that went round in a circle when an app
// was dropped near the dock's end. tst_qml.cpp gives the apps.
import QtQuick
import QtTest
import MFruit
import MFruit.Shell
import "../.."

Item {
    width: 400
    height: 400

    HomeScreen {
        id: home

        anchors.fill: parent
        topInset: 32
        bottomInset: 80
        // As Dock.qml's area.
        dockArea: Qt.rect(shelf.x + shelf.dropRect.x, shelf.y + shelf.dropRect.y, shelf.dropRect.width, shelf.dropRect.height)
        onDroppedOnDock: desktopId => shelf.accept(desktopId)
    }

    DockShelf {
        id: shelf

        y: parent.height - height
        width: parent.width
        height: implicitHeight
        model: DockApps
        iconSize: 40
        bottomGap: 4
        dropTarget: home.overDock
        dropKey: home.dockKey
        dropX: home.pointer.x - width / 2
        onPlaced: (key, position) => DockApps.place(key, position)
    }

    TestCase {
        property var pinnedBefore: []

        name: "DockDrop"
        when: windowShown

        function initTestCase() {
            pinnedBefore = DockApps.pinned.slice();
            HomeLayout.reset();
            wait(700); // until moves animate
        }

        function pinOnly(ids) {
            for (const id of DockApps.pinned.slice())
                DockApps.unpin(id);
            for (const id of ids)
                DockApps.pin(id);
        }

        function init() {
            pinOnly(["alder.desktop", "birch.desktop", "cedar.desktop"]);
            HomeLayout.reset();
            tryVerify(() => !shelf.settling);
            wait(300);
            failOnWarning(/Binding loop/);
        }

        function test_drop_data() {
            const rows = [];
            for (const reduced of [false, true]) {
                // How far along the area: its ends, the end icons, the middle.
                for (const [tag, along, position] of [["first", 0.01, 0], ["middle", 0.5, 1],
                                                      ["over the last", 0.85, 3], ["last", 0.99, 3]])
                    rows.push({ tag: tag + (reduced ? ", Reduce Motion" : ""), along: along, position: position, reduced: reduced });
            }
            return rows;
        }

        function test_drop(data) {
            Theme.reduceMotion = data.reduced;
            const cell = findChild(home, "cell app:elm.desktop");
            verify(cell);
            const from = cell.mapToItem(home, cell.width / 2, Theme.space.xxs + home.iconSize / 2);
            const area = home.dockArea;
            const x = area.x + area.width * data.along, y = area.y + area.height / 2;
            mousePress(home, from.x, from.y);
            wait(600); // press and hold
            for (let i = 1; i <= 6; i++)
                mouseMove(home, from.x + (x - from.x) * i / 6, from.y + (y - from.y) * i / 6, -1, Qt.LeftButton);
            verify(home.overDock);
            // There is room for it, and the dock is where it was for that.
            tryVerify(() => Math.abs(shelf.shelfRect.width - (shelf.restWidth + shelf.step + 2 * shelf.padding)) < 0.01);
            compare(home.dockArea, area);
            verify(home.overDock);
            mouseRelease(home, x, y);
            compare(DockApps.pinned.indexOf("elm.desktop"), data.position);
            tryVerify(() => !shelf.settling);
            verify(!home.overDock);
            // Away from the dock, whose icons grow under the pointer.
            mouseMove(home, 5, 5);
            tryCompare(shelf, "grow", 0);
            tryVerify(() => Math.abs(shelf.shelfRect.width - (shelf.restWidth + 2 * shelf.padding)) < 0.01);
        }

        // Slowly along the dock and over each of its edges, from one app in
        // it to three: whether the app is over the dock changes only as the
        // pointer crosses the area, never by the room made for it.
        function test_alongTheEdges_data() {
            const rows = [];
            for (const reduced of [false, true])
                for (const pinned of [1, 2, 3])
                    rows.push({ tag: pinned + " in the dock" + (reduced ? ", Reduce Motion" : ""), pinned: pinned, reduced: reduced });
            return rows;
        }
        function test_alongTheEdges(data) {
            Theme.reduceMotion = data.reduced;
            pinOnly(["alder.desktop", "birch.desktop", "cedar.desktop"].slice(0, data.pinned));
            tryVerify(() => !shelf.settling);
            wait(300);
            const cell = findChild(home, "cell app:elm.desktop");
            const from = cell.mapToItem(home, cell.width / 2, Theme.space.xxs + home.iconSize / 2);
            const area = home.dockArea;
            const middle = area.y + area.height / 2;
            mousePress(home, from.x, from.y);
            wait(600); // press and hold
            mouseMove(home, from.x + 20, from.y + 20, -1, Qt.LeftButton);
            // Whole pixels: that is what a test's mouse has.
            const to = (fx, fy) => {
                const x = Math.round(fx), y = Math.round(fy);
                mouseMove(home, x, y, -1, Qt.LeftButton);
                compare(home.overDock, x >= area.x && x < area.x + area.width && y >= area.y && y < area.y + area.height, x + "," + y + " in " + area);
                compare(home.dockArea, area);
            };
            // Across, over both ends, then down through the top edge near each.
            for (let x = Math.round(area.x) - 24; x < area.x + area.width + 24; x++)
                to(x, middle);
            for (const x of [area.x + 4, area.x + area.width / 2, area.x + area.width - 4]) {
                for (let y = Math.round(area.y) - 12; y < area.y + 12; y++)
                    to(x, y);
            }
            mouseMove(home, from.x, from.y, -1, Qt.LeftButton);
            mouseRelease(home, from.x, from.y);
            mouseMove(home, 5, 5);
            tryVerify(() => !home.overDock);
        }

        function cleanupTestCase() {
            Theme.reduceMotion = false;
            pinOnly(pinnedBefore);
            HomeLayout.reset();
        }
    }
}
