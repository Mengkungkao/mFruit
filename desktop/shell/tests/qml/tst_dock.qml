// The dock's shelf with the mouse: the icons grow under the pointer, the
// nearest most, and the name of the one under it shows above it; they
// shrink back when it leaves. A tap starts the app. A divider comes before
// the first app that is not pinned; a dot under each app that runs; an app
// that is starting bounces, or under Reduce Motion its dot pulses. With
// auto-hide, the shelf hides below the edge and the pointer or a finger at
// the edge brings it back.
import QtQuick
import QtTest
import MFruit
import "../.."

Item {
    width: 800
    height: 200

    ListModel {
        id: apps
    }

    DockShelf {
        id: shelf

        y: parent.height - height
        width: parent.width
        height: implicitHeight
        model: apps
        iconSize: 40
        bottomGap: 4
    }

    TestCase {
        name: "Dock"
        when: windowShown

        SignalSpy {
            id: activated

            target: shelf
            signalName: "activated"
        }

        function app(name, running) {
            return { name: name, iconName: "", running: running, active: false, launching: false,
                     firstUnpinned: false };
        }

        function init() {
            Theme.reduceMotion = false;
            shelf.autoHide = false;
            shelf.touchHold = 3000;
            apps.clear();
            apps.append(app("Alder", false));
            apps.append(app("Birch", true));
            apps.append(app("Cedar", false));
            apps.append(app("Elm", true));
            apps.append(app("Fir", true));
            apps.setProperty(3, "firstUnpinned", true);
            apps.setProperty(1, "active", true);
            mouseMove(shelf, 5, 5);
            tryCompare(shelf, "grow", 0);
            activated.clear();
            settle();
        }

        // Waits until the shelf and the icons, which slide when apps come
        // and go, are where they belong.
        function settle() {
            tryVerify(() => Math.abs(shelf.shelfRect.y - shelf.headroom) < 0.01);
            tryVerify(() => Math.abs(shelf.shelfRect.width - (shelf.restWidth + 2 * shelf.padding)) < 0.01
                      && Math.abs(shelf.shelfRect.x + shelf.shelfRect.width / 2 - shelf.width / 2) <= 1);
            for (let i = 0; i < shelf.count; i++) {
                const s = slot(i);
                tryVerify(() => Math.abs(s.mapToItem(shelf, s.iconLeft + shelf.iconSize / 2, 0).x
                                         - (shelf.width / 2 + shelf.restCentre(i))) <= 1);
            }
        }

        function sameRect(a, b) {
            return Math.abs(a.x - b.x) < 0.01 && Math.abs(a.y - b.y) < 0.01 && Math.abs(a.width - b.width) < 0.01
                && Math.abs(a.height - b.height) < 0.01;
        }

        function slot(index) {
            return findChild(shelf, "dockSlot" + index);
        }

        // Where an app's icon is at rest, in the shelf.
        function iconPoint(index) {
            return Qt.point(shelf.width / 2 + shelf.restCentre(index), shelf.headroom + shelf.shelfHeight / 2);
        }

        function test_atRest() {
            compare(shelf.count, 5);
            compare(shelf.dividerIndex, 3);
            compare(shelf.hoveredIndex, -1);
            // Five icons, four gaps and the divider with its gap, in the
            // middle; the shelf just round them.
            compare(shelf.restWidth, 5 * 40 + 4 * shelf.spacing + shelf.dividerWidth + shelf.spacing);
            fuzzyCompare(shelf.shelfRect.width, shelf.restWidth + 2 * shelf.padding, 0.01);
            compare(shelf.shelfRect.height, 40 + 2 * shelf.padding);
            fuzzyCompare(shelf.shelfRect.x + shelf.shelfRect.width / 2, shelf.width / 2, 1);
            // Only the shelf takes the pointer.
            compare(shelf.inputRect, shelf.shelfRect);
            compare(shelf.inputRect.height, shelf.shelfHeight);
            for (let i = 0; i < 5; i++) {
                compare(shelf.scaleAt(i), 1);
                compare(slot(i).width, slot(i).iconLeft + 40);
            }
            // Each icon's middle where restCentre says.
            for (let i = 0; i < 5; i++) {
                const s = slot(i);
                const middle = s.mapToItem(shelf, s.iconLeft + 20, 0).x;
                fuzzyCompare(middle, shelf.width / 2 + shelf.restCentre(i), 1);
            }
            // The divider sits between the pinned apps and the others.
            verify(shelf.restCentre(3) - shelf.restCentre(2) > 40 + shelf.spacing);
            compare(slot(3).iconLeft, shelf.dividerWidth + shelf.spacing);
            compare(slot(2).iconLeft, 0);
        }

        function test_runningDots() {
            const dots = [];
            for (let i = 0; i < 5; i++)
                dots.push(findChild(slot(i), "runningDot").visible);
            compare(dots, [false, true, false, true, true]);
            // The app with the focus has the accent colour.
            compare(findChild(slot(1), "runningDot").color, Theme.color.accent);
            compare(findChild(slot(3), "runningDot").color, Theme.color.secondaryLabel);
        }

        function test_growsUnderThePointer() {
            const p = iconPoint(2);
            mouseMove(shelf, p.x, p.y);
            tryCompare(shelf, "grow", 1);
            compare(shelf.hoveredIndex, 2);
            fuzzyCompare(shelf.scaleAt(2), shelf.magnification, 0.01);
            // Less with distance, the same on both sides.
            verify(shelf.scaleAt(1) > 1 && shelf.scaleAt(1) < shelf.scaleAt(2));
            verify(shelf.scaleAt(0) < shelf.scaleAt(1));
            // The grown icon is wider in the row, and taller above the shelf.
            tryVerify(() => slot(2).width > slot(2).iconLeft + 40 * 1.45);
            // The grown icons above the shelf take the pointer too.
            verify(shelf.inputRect.height > shelf.shelfRect.height);
            // Its name, over it.
            const name = findChild(shelf, "dockName");
            tryCompare(name, "opacity", 1);
            verify(name.y + name.height <= shelf.headroom);
            const middle = slot(2).mapToItem(shelf, slot(2).iconLeft + slot(2).width / 2, 0).x;
            fuzzyCompare(name.x + name.width / 2, middle, 2);
            // To the next app, between two: the name follows.
            const q = iconPoint(4);
            mouseMove(shelf, q.x, q.y);
            tryCompare(shelf, "hoveredIndex", 4);
            fuzzyCompare(shelf.scaleAt(4), shelf.magnification, 0.01);
            compare(shelf.scaleAt(0), 1);
        }

        function test_shrinksWhenThePointerLeaves() {
            const p = iconPoint(1);
            mouseMove(shelf, p.x, p.y);
            tryCompare(shelf, "grow", 1);
            mouseMove(shelf, p.x, shelf.height + 40);
            mouseMove(shelf, 5, 5);
            tryCompare(shelf, "grow", 0);
            compare(shelf.hoveredIndex, -1);
            tryCompare(findChild(shelf, "dockName"), "opacity", 0);
            compare(shelf.inputRect, shelf.shelfRect);
            for (let i = 0; i < 5; i++)
                compare(shelf.scaleAt(i), 1);
        }

        function test_tapStarts() {
            const p = iconPoint(3);
            mouseMove(shelf, p.x, p.y);
            tryCompare(shelf, "grow", 1);
            // Taps the icon where it is now, grown.
            const s = slot(3);
            const at = s.mapToItem(shelf, s.iconLeft + (s.width - s.iconLeft) / 2, s.height - 10);
            mouseClick(shelf, at.x, at.y);
            compare(activated.count, 1);
            compare(activated.signalArguments[0][0], 3);
        }

        function test_launchingBounces() {
            apps.setProperty(0, "launching", true);
            const s = slot(0);
            // The dot shows while it starts, and the icon goes up and comes
            // down again.
            verify(findChild(s, "runningDot").visible);
            tryVerify(() => s.lift > 10, 2000);
            tryVerify(() => s.lift === 0, 2000);
            apps.setProperty(0, "launching", false);
            tryCompare(s, "lift", 0);
            verify(!findChild(s, "runningDot").visible);
        }

        function test_launchingUnderReduceMotion() {
            Theme.reduceMotion = true;
            apps.setProperty(0, "launching", true);
            const s = slot(0);
            const dot = findChild(s, "runningDot");
            // No bounce: the dot pulses instead.
            tryVerify(() => dot.opacity < 0.6, 2000);
            compare(s.lift, 0);
            apps.setProperty(0, "launching", false);
            tryCompare(dot, "opacity", 1);
        }

        function test_lettersForAppsWithoutIcons() {
            // None of these apps has an icon: each shows its first letter.
            const letter = findChild(slot(1), "letter");
            verify(letter.visible);
            compare(letter.text, "B");
        }

        // At rest, an app that comes or goes: the icons and the shelf end
        // where they belong, in the middle.
        function test_appsComeAndGo() {
            apps.append(app("Hazel", true));
            compare(shelf.count, 6);
            settle();
            apps.remove(1);
            compare(shelf.count, 5);
            settle();
        }

        // A long name over the first app of a dock at the screen's left edge
        // stays on the screen.
        function test_longNameStaysOnTheScreen() {
            apps.setProperty(0, "name", "A very long app name that is wider than the dock is from the edge");
            shelf.width = shelf.restWidth + 2 * shelf.padding;
            const p = iconPoint(0);
            mouseMove(shelf, p.x, p.y);
            const name = findChild(shelf, "dockName");
            tryCompare(name, "opacity", 1);
            verify(name.width > shelf.width / 2);
            compare(name.x, 0);
            shelf.width = Qt.binding(() => shelf.parent.width);
        }

        // An app's window shows: the shelf slides down out of sight, and
        // only a thin strip along the edge under it takes the pointer. The
        // pointer there brings it back; it stays while the pointer is on
        // it, and goes a moment after it leaves.
        function test_autoHide() {
            shelf.autoHide = true;
            verify(!shelf.shown);
            tryCompare(shelf, "hidden", true);
            verify(shelf.shelfRect.y >= shelf.height);
            compare(shelf.inputRect.height, shelf.revealHeight);
            compare(shelf.inputRect.y + shelf.inputRect.height, shelf.height);
            fuzzyCompare(shelf.inputRect.x, shelf.shelfRect.x, 0.01);
            fuzzyCompare(shelf.inputRect.width, shelf.shelfRect.width, 0.01);
            // The pointer at the edge, under the shelf.
            mouseMove(shelf, shelf.width / 2, shelf.height - 1);
            tryCompare(shelf, "shown", true);
            verify(!shelf.hidden);
            tryVerify(() => Math.abs(shelf.shelfRect.y - shelf.headroom) < 0.01);
            // From the shelf down to the edge takes the pointer, so it can
            // come up onto the icons without leaving.
            compare(shelf.inputRect.y + shelf.inputRect.height, shelf.height);
            verify(shelf.inputRect.y <= shelf.shelfRect.y);
            const p = iconPoint(2);
            mouseMove(shelf, p.x, p.y);
            tryCompare(shelf, "grow", 1);
            wait(shelf.hideDelay + 200);
            verify(shelf.shown);
            // Off it: a moment later it goes.
            mouseMove(shelf, 5, 5);
            verify(shelf.shown);
            tryCompare(shelf, "shown", false, shelf.hideDelay + 1000);
            tryCompare(shelf, "hidden", true);
            compare(shelf.grow, 0);
        }

        // An app opens while the pointer is on the shelf (its icon was just
        // tapped): the shelf stays until the pointer leaves. The last window
        // goes: the shelf comes back for good.
        function test_autoHideWithThePointerOnTheShelf() {
            const p = iconPoint(1);
            mouseMove(shelf, p.x, p.y);
            tryCompare(shelf, "grow", 1);
            shelf.autoHide = true;
            verify(shelf.shown);
            wait(shelf.hideDelay + 200);
            verify(shelf.shown);
            mouseMove(shelf, 5, 5);
            tryCompare(shelf, "hidden", true, shelf.hideDelay + 1500);
            shelf.autoHide = false;
            verify(shelf.shown);
            verify(!shelf.hidden);
            settle();
            verify(sameRect(shelf.inputRect, shelf.shelfRect));
        }

        // Under Reduce Motion the shelf fades where it is, and does not
        // slide.
        function test_autoHideUnderReduceMotion() {
            Theme.reduceMotion = true;
            shelf.autoHide = true;
            tryCompare(shelf, "hidden", true);
            compare(shelf.shelfRect.y, shelf.headroom);
            mouseMove(shelf, shelf.width / 2, shelf.height - 1);
            tryCompare(shelf, "hidden", false);
            compare(shelf.shelfRect.y, shelf.headroom);
        }

        // A finger at the edge brings the shelf back. There is no hover to
        // leave, so it goes a while after the touch.
        function test_touchBringsItBack() {
            shelf.autoHide = true;
            shelf.touchHold = 800;
            tryCompare(shelf, "hidden", true);
            const touch = touchEvent(shelf);
            touch.press(0, shelf, shelf.width / 2, shelf.height - 1).commit();
            touch.release(0, shelf, shelf.width / 2, shelf.height - 1).commit();
            tryCompare(shelf, "shown", true);
            tryCompare(shelf, "shown", false, 3000);
            tryCompare(shelf, "hidden", true);
        }

        function test_emptyDock() {
            apps.clear();
            compare(shelf.count, 0);
            compare(shelf.dividerIndex, -1);
            // Still a shelf, one icon wide, once the row is laid out again.
            tryVerify(() => Math.abs(shelf.shelfRect.width - (40 + 2 * shelf.padding)) < 0.01);
        }
    }
}
