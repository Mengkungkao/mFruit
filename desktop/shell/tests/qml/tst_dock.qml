// The dock's shelf with the mouse: the icons grow under the pointer, the
// nearest most, and the name of the one under it shows above it; they
// shrink back when it leaves. A tap starts the app. A divider comes before
// the first app that is not pinned; a dot under each app that runs; an app
// that is starting bounces, or under Reduce Motion its dot pulses. The
// shelf in front shows only when the pointer or a finger at the edge, or the
// pointer on the dock under the windows, brings it forward: over windows it
// fades in where it is, over a maximised window it slides up from below the
// edge.
import QtQuick
import QtTest
import MFruit
import MFruit.Shell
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
        // As DockApps does for the apps that are pinned already.
        onPlaced: (key, position) => {
            for (let i = 0; i < apps.count; i++) {
                if (apps.get(i).key === key && i < 3)
                    apps.move(i, position, 1);
            }
        }
    }

    TestCase {
        name: "Dock"
        when: windowShown

        SignalSpy {
            id: activated

            target: shelf
            signalName: "activated"
        }

        SignalSpy {
            id: menuAsked

            target: shelf
            signalName: "menuRequested"
        }

        SignalSpy {
            id: touched

            target: shelf
            signalName: "touched"
        }

        SignalSpy {
            id: placed

            target: shelf
            signalName: "placed"
        }

        SignalSpy {
            id: takenOut

            target: shelf
            signalName: "takenOut"
        }

        SignalSpy {
            id: letDown

            target: shelf
            signalName: "letDown"
        }

        function app(name, running) {
            return { key: name.toLowerCase() + ".desktop", name: name, iconName: "", running: running, active: false, launching: false,
                     firstUnpinned: false };
        }

        function init() {
            Theme.reduceMotion = false;
            shelf.front = false;
            shelf.mode = DockShelf.Rest;
            shelf.held = false;
            shelf.touchHold = 3000;
            shelf.arranging = false;
            shelf.replaced = false;
            shelf.solid = false;
            shelf.always = false;
            shelf.away = false;
            shelf.dropTarget = false;
            shelf.magnification = 1.5;
            shelf.iconSize = 40;
            apps.clear();
            apps.append(app("Alder", false));
            apps.append(app("Birch", true));
            apps.append(app("Cedar", false));
            apps.append(app("Elm", true));
            apps.append(app("Fir", true));
            apps.setProperty(3, "firstUnpinned", true);
            apps.setProperty(1, "active", true);
            mouseMove(shelf, 5, 5);
            // Exactly 0: tryCompare takes the last of the shrinking for it.
            tryVerify(() => shelf.grow === 0);
            activated.clear();
            menuAsked.clear();
            placed.clear();
            takenOut.clear();
            letDown.clear();
            shelf.carried = false;
            shelf.landingKey = "";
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

        // A right click, the mouse held or a finger held: the app's menu,
        // over its icon, and the app does not start.
        function test_asksForTheMenu_data() {
            return [{ tag: "right click", how: "right", touch: false }, { tag: "mouse held", how: "hold", touch: false },
                    { tag: "finger held", how: "touch", touch: true }];
        }
        function test_asksForTheMenu(data) {
            const p = iconPoint(3);
            if (data.how === "right") {
                mouseClick(shelf, p.x, p.y, Qt.RightButton);
            } else if (data.how === "hold") {
                mousePress(shelf, p.x, p.y);
                tryCompare(menuAsked, "count", 1);
                mouseRelease(shelf, p.x, p.y);
            } else {
                const touch = touchEvent(shelf);
                touch.press(0, shelf, p.x, p.y).commit();
                tryCompare(menuAsked, "count", 1);
                touch.release(0, shelf, p.x, p.y).commit();
            }
            wait(50);
            compare(menuAsked.count, 1);
            compare(activated.count, 0);
            compare(menuAsked.signalArguments[0][0], "elm.desktop");
            const anchor = menuAsked.signalArguments[0][1];
            verify(anchor.x <= p.x && anchor.x + anchor.width >= p.x, anchor + " " + p.x);
            compare(anchor.y, shelf.shelfRect.y);
            compare(menuAsked.signalArguments[0][2], data.touch);
        }

        function test_aFingersTapOnlyStarts() {
            const p = iconPoint(3);
            const touch = touchEvent(shelf);
            touch.press(0, shelf, p.x, p.y).commit();
            touch.release(0, shelf, p.x, p.y).commit();
            tryCompare(activated, "count", 1);
            wait(600);
            compare(activated.count, 1);
            compare(menuAsked.count, 0);
        }

        function test_showsWhereAnAppWouldBeDropped() {
            const mark = findChild(shelf, "dropTarget");
            verify(!mark.visible);
            shelf.dropTarget = true;
            tryCompare(mark, "opacity", 1);
            shelf.dropTarget = false;
            tryCompare(mark, "visible", false);
        }

        // The apps' names, in order.
        function order() {
            const names = [];
            for (let i = 0; i < apps.count; i++)
                names.push(apps.get(i).name);
            return names.join(" ");
        }

        // Presses an app and moves to a point of the shelf, in steps, as a
        // hand does.
        function dragFrom(index, to) {
            shelf.arranging = true;
            pressAndMove(index, to);
        }

        function pressAndMove(index, to) {
            const p = iconPoint(index);
            mousePress(shelf, p.x, p.y);
            for (let i = 1; i <= 6; i++)
                mouseMove(shelf, p.x + (to.x - p.x) * i / 6, p.y + (to.y - p.y) * i / 6, -1, Qt.LeftButton);
        }

        function middleOf(index) {
            const s = slot(index);
            return s.mapToItem(shelf, s.iconLeft + shelf.iconSize / 2, 0).x;
        }

        // Along the shelf: the others make room meanwhile, and it lands there.
        function test_dragSwapsPlaces_data() {
            return [{ tag: "right", from: 0, to: 2, others: [1, 2], by: -1, position: 2, after: "Birch Cedar Alder Elm Fir" },
                    { tag: "left", from: 2, to: 0, others: [0, 1], by: 1, position: 0, after: "Cedar Alder Birch Elm Fir" }];
        }
        function test_dragSwapsPlaces(data) {
            const places = [0, 1, 2, 3, 4].map(i => shelf.width / 2 + shelf.restCentre(i));
            dragFrom(data.from, iconPoint(data.to));
            compare(shelf.dragKey, apps.get(data.from).key);
            compare(shelf.gapAt, data.position);
            tryCompare(shelf, "grow", 0);
            for (const i of data.others)
                tryVerify(() => Math.abs(middleOf(i) - places[i] - data.by * shelf.step) <= 1);
            // The others past the divider stay, and the shelf as wide.
            fuzzyCompare(middleOf(3), places[3], 1);
            tryVerify(() => Math.abs(shelf.shelfRect.width - shelf.restWidth - 2 * shelf.padding) < 0.01);
            mouseRelease(shelf, iconPoint(data.to).x, iconPoint(data.to).y);
            tryCompare(letDown, "count", 1);
            compare(placed.count, 1);
            compare(placed.signalArguments[0][1], data.position);
            compare(order(), data.after);
            // It is no tap, and everything is in its place at once.
            compare(activated.count, 0);
            compare(takenOut.count, 0);
            for (let i = 0; i < 5; i++)
                compare(slot(i).shift, 0);
            mouseMove(shelf, 5, 5);
            tryVerify(() => shelf.grow === 0);
            settle();
        }

        // While the home screen is not arranged the apps stay where they are:
        // a finger that swipes up from the bottom, or a mouse that moves off
        // an icon, drags nothing, starts nothing and opens no menu.
        function test_staysUnlessArranging_data() {
            return [{ tag: "up", x: 0, y: -150, front: false }, { tag: "along", x: 80, y: 0, front: false },
                    { tag: "up, over an app", x: 0, y: -150, front: true }];
        }
        function test_staysUnlessArranging(data) {
            shelf.front = data.front;
            shelf.mode = data.front ? DockShelf.Hide : DockShelf.Rest;
            if (data.front) {
                mouseMove(shelf, shelf.width / 2, shelf.height - 1);
                tryCompare(shelf, "revealed", true);
                tryVerify(() => Math.abs(shelf.shelfRect.y - shelf.headroom) < 0.01);
            }
            const from = iconPoint(0);
            const touch = touchEvent(shelf);
            touch.press(0, shelf, from.x, from.y).commit();
            for (let i = 1; i <= 6; i++) {
                touch.move(0, shelf, from.x + data.x * i / 6, from.y + data.y * i / 6).commit();
                compare(shelf.dragKey, "");
            }
            touch.release(0, shelf, from.x + data.x, from.y + data.y).commit();
            pressAndMove(0, Qt.point(from.x + data.x, from.y + data.y));
            compare(shelf.dragKey, "");
            mouseRelease(shelf, from.x + data.x, from.y + data.y);
            wait(50);
            compare(letDown.count, 0);
            compare(placed.count, 0);
            compare(takenOut.count, 0);
            compare(activated.count, 0);
            compare(menuAsked.count, 0);
            compare(order(), "Alder Birch Cedar Elm Fir");
        }

        function test_dragWithAFinger() {
            shelf.arranging = true;
            const from = iconPoint(0), to = iconPoint(1);
            const touch = touchEvent(shelf);
            touch.press(0, shelf, from.x, from.y).commit();
            for (let i = 1; i <= 6; i++)
                touch.move(0, shelf, from.x + (to.x - from.x) * i / 6, from.y).commit();
            compare(shelf.dragKey, "alder.desktop");
            touch.release(0, shelf, to.x, to.y).commit();
            tryCompare(letDown, "count", 1);
            compare(order(), "Birch Alder Cedar Elm Fir");
            compare(activated.count, 0);
            compare(menuAsked.count, 0);
        }

        // Off the shelf: it closes up, and the app is taken out.
        function test_dragOut() {
            dragFrom(1, Qt.point(iconPoint(1).x, 5));
            verify(!shelf.overShelf);
            verify(shelf.dragPinned);
            compare(shelf.gapAt, -1);
            tryVerify(() => Math.abs(shelf.shelfRect.width - (shelf.restWidth - shelf.step + 2 * shelf.padding)) < 0.01);
            // Back on it, there is room again.
            mouseMove(shelf, iconPoint(1).x, iconPoint(1).y, -1, Qt.LeftButton);
            compare(shelf.gapAt, 1);
            mouseMove(shelf, iconPoint(1).x, 5, -1, Qt.LeftButton);
            mouseRelease(shelf, iconPoint(1).x, 5);
            tryCompare(letDown, "count", 1);
            compare(takenOut.count, 1);
            compare(takenOut.signalArguments[0][0], "birch.desktop");
            compare(placed.count, 0);
            compare(activated.count, 0);
        }

        // An app that only runs: past the divider it stays, off the shelf it
        // comes back, and before the divider it is pinned.
        function test_dragAnAppThatOnlyRuns() {
            dragFrom(3, iconPoint(4));
            verify(shelf.stays);
            mouseRelease(shelf, iconPoint(4).x, iconPoint(4).y);
            tryCompare(letDown, "count", 1);
            dragFrom(3, Qt.point(iconPoint(3).x, 5));
            verify(shelf.stays && !shelf.dragPinned);
            mouseRelease(shelf, iconPoint(3).x, 5);
            tryCompare(letDown, "count", 2);
            compare(placed.count, 0);
            compare(takenOut.count, 0);
            compare(order(), "Alder Birch Cedar Elm Fir");
            dragFrom(4, iconPoint(1));
            verify(!shelf.stays);
            mouseRelease(shelf, iconPoint(1).x, iconPoint(1).y);
            tryCompare(letDown, "count", 3);
            compare(placed.count, 1);
            compare(placed.signalArguments[0][0], "fir.desktop");
            compare(placed.signalArguments[0][1], 1);
        }

        // A pinned app dropped past the divider is the last of the pinned.
        function test_dragPastTheDivider() {
            dragFrom(0, iconPoint(4));
            compare(shelf.gapAt, 2);
            mouseRelease(shelf, iconPoint(4).x, iconPoint(4).y);
            tryCompare(letDown, "count", 1);
            compare(placed.signalArguments[0][1], 2);
        }

        // An app from the home screen has room where it is.
        function test_roomForAnAppFromTheHomeScreen() {
            const first = shelf.width / 2 + shelf.restCentre(0), last = shelf.width / 2 + shelf.restCentre(4);
            shelf.dropKey = "hazel.desktop";
            shelf.dropX = iconPoint(1).x - shelf.width / 2;
            shelf.dropTarget = true;
            compare(shelf.gapAt, 1);
            tryVerify(() => Math.abs(shelf.shelfRect.width - (shelf.restWidth + shelf.step + 2 * shelf.padding)) < 0.01);
            tryVerify(() => Math.abs(middleOf(0) - first + shelf.step / 2) <= 1 && Math.abs(middleOf(4) - last - shelf.step / 2) <= 1);
            shelf.accept("hazel.desktop");
            compare(placed.signalArguments[0][1], 1);
            shelf.dropTarget = false;
            tryVerify(() => !shelf.settling);
            settle();
            tryCompare(findChild(shelf, "dropTarget"), "visible", false);
        }

        // Carried over the screen, its place is empty until it has landed.
        function test_carriedLeavesItsPlaceEmpty() {
            dragFrom(0, iconPoint(1));
            verify(!slot(0).lifted);
            shelf.carried = true;
            verify(slot(0).lifted);
            mouseRelease(shelf, iconPoint(1).x, iconPoint(1).y);
            tryCompare(letDown, "count", 1);
            compare(shelf.landingKey, "alder.desktop");
            verify(slot(1).lifted && !slot(0).lifted);
            shelf.landingKey = "";
            shelf.carried = false;
            verify(!slot(1).lifted);
        }

        // In front of the windows, it stays while an app is dragged.
        function test_frontStaysWhileDragging() {
            shelf.front = true;
            shelf.mode = DockShelf.Behind;
            mouseMove(shelf, shelf.width / 2, shelf.height - 1);
            tryCompare(shelf, "revealed", true);
            dragFrom(1, Qt.point(iconPoint(1).x, 5));
            compare(shelf.dragKey, "birch.desktop");
            wait(shelf.hideDelay + 200);
            verify(shelf.shown);
            mouseRelease(shelf, iconPoint(1).x, 5);
            tryCompare(takenOut, "count", 1);
            tryCompare(shelf, "revealed", false);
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
        // The shelf in front, with no window showing: there is nothing to
        // come over, and the dock on the desktop is all there is.
        function test_frontAtRest() {
            shelf.front = true;
            tryCompare(shelf, "hidden", true);
            mouseMove(shelf, shelf.width / 2, shelf.height - 1);
            const p = iconPoint(2);
            mouseMove(shelf, p.x, p.y);
            wait(100);
            verify(!shelf.shown);
            shelf.held = true;
            verify(!shelf.shown);
            touched.clear();
            const touch = touchEvent(shelf);
            touch.press(0, shelf, shelf.width / 2, shelf.height - 1).commit();
            touch.release(0, shelf, shelf.width / 2, shelf.height - 1).commit();
            compare(touched.count, 1);
            verify(!shelf.shown);
        }

        // Windows show: the shelf in front stays back, in its place; the
        // strip along the edge under it takes the pointer. At the edge it
        // comes forward, fading in where it is, and goes back the same way
        // a moment after the pointer leaves.
        function test_frontOverWindows() {
            shelf.front = true;
            shelf.mode = DockShelf.Behind;
            tryCompare(shelf, "hidden", true);
            fuzzyCompare(shelf.shelfRect.y, shelf.headroom, 0.01);
            compare(shelf.inputRect.height, shelf.revealHeight);
            compare(shelf.inputRect.y + shelf.inputRect.height, shelf.height);
            fuzzyCompare(shelf.inputRect.x, shelf.shelfRect.x, 0.01);
            fuzzyCompare(shelf.inputRect.width, shelf.shelfRect.width, 0.01);
            mouseMove(shelf, shelf.width / 2, shelf.height - 1);
            tryCompare(shelf, "shown", true);
            verify(!shelf.hidden);
            fuzzyCompare(shelf.shelfRect.y, shelf.headroom, 0.01);
            // From the shelf down to the edge takes the pointer.
            compare(shelf.inputRect.y + shelf.inputRect.height, shelf.height);
            verify(shelf.inputRect.y <= shelf.shelfRect.y);
            const p = iconPoint(2);
            mouseMove(shelf, p.x, p.y);
            tryCompare(shelf, "grow", 1);
            wait(shelf.hideDelay + 200);
            verify(shelf.shown);
            mouseMove(shelf, 5, 5);
            verify(shelf.shown);
            tryCompare(shelf, "shown", false, shelf.hideDelay + 1000);
            tryCompare(shelf, "hidden", true);
            fuzzyCompare(shelf.shelfRect.y, shelf.headroom, 0.01);
            compare(shelf.grow, 0);
        }

        // The pointer on the dock under the windows, where they leave it:
        // the shelf in front comes over it, and stays while it is there.
        function test_heldByTheDockUnderTheWindows() {
            shelf.front = true;
            shelf.mode = DockShelf.Behind;
            tryCompare(shelf, "hidden", true);
            shelf.held = true;
            verify(shelf.shown);
            wait(shelf.hideDelay + 200);
            verify(shelf.shown);
            shelf.held = false;
            verify(shelf.shown);
            tryCompare(shelf, "shown", false, shelf.hideDelay + 1000);
        }

        // A maximised window covers the dock: the shelf in front waits below
        // the edge, slides up when the pointer comes to it, and back down.
        function test_frontOverAMaximisedWindow() {
            shelf.front = true;
            shelf.mode = DockShelf.Hide;
            tryCompare(shelf, "hidden", true);
            tryVerify(() => shelf.shelfRect.y >= shelf.height);
            compare(shelf.inputRect.height, shelf.revealHeight);
            compare(shelf.inputRect.y + shelf.inputRect.height, shelf.height);
            mouseMove(shelf, shelf.width / 2, shelf.height - 1);
            tryCompare(shelf, "shown", true);
            verify(shelf.shelfRect.y > shelf.headroom);
            tryVerify(() => Math.abs(shelf.shelfRect.y - shelf.headroom) < 0.01);
            mouseMove(shelf, 5, 5);
            tryCompare(shelf, "hidden", true, shelf.hideDelay + 1000);
            tryVerify(() => shelf.shelfRect.y >= shelf.height);
        }

        // An app opens while the pointer is on the shelf in front (its icon
        // was just tapped): it stays until the pointer leaves. The last
        // window goes: it stays back.
        function test_frontWithThePointerOnIt() {
            shelf.front = true;
            shelf.mode = DockShelf.Behind;
            tryCompare(shelf, "hidden", true);
            mouseMove(shelf, shelf.width / 2, shelf.height - 1);
            tryCompare(shelf, "shown", true);
            const p = iconPoint(1);
            mouseMove(shelf, p.x, p.y);
            tryCompare(shelf, "grow", 1);
            shelf.mode = DockShelf.Hide;
            verify(shelf.shown);
            wait(shelf.hideDelay + 200);
            verify(shelf.shown);
            mouseMove(shelf, 5, 5);
            tryCompare(shelf, "hidden", true, shelf.hideDelay + 1500);
            shelf.mode = DockShelf.Rest;
            verify(!shelf.shown);
            mouseMove(shelf, p.x, p.y);
            wait(100);
            verify(!shelf.shown);
        }

        // Windows show, then one is maximised while the shelf in front is
        // back: it stays out of sight, and does not cross the window.
        function test_frontStaysBackWhenAWindowIsMaximised() {
            shelf.front = true;
            shelf.mode = DockShelf.Behind;
            tryCompare(shelf, "hidden", true);
            shelf.mode = DockShelf.Hide;
            for (let i = 0; i < 10; i++) {
                verify(shelf.hidden);
                wait(30);
            }
            shelf.mode = DockShelf.Behind;
            for (let i = 0; i < 10; i++) {
                verify(shelf.hidden);
                wait(30);
            }
        }

        // Under Reduce Motion the shelf in front fades where it is, and does
        // not slide.
        function test_frontUnderReduceMotion() {
            Theme.reduceMotion = true;
            shelf.front = true;
            shelf.mode = DockShelf.Hide;
            tryCompare(shelf, "hidden", true);
            compare(shelf.shelfRect.y, shelf.headroom);
            mouseMove(shelf, shelf.width / 2, shelf.height - 1);
            tryCompare(shelf, "hidden", false);
            compare(shelf.shelfRect.y, shelf.headroom);
        }

        // A finger at the edge brings the shelf in front forward. There is
        // no hover to leave, so it goes a while after the touch.
        function test_touchBringsItForward() {
            shelf.front = true;
            shelf.mode = DockShelf.Hide;
            shelf.touchHold = 800;
            tryCompare(shelf, "hidden", true);
            const touch = touchEvent(shelf);
            touch.press(0, shelf, shelf.width / 2, shelf.height - 1).commit();
            touch.release(0, shelf, shelf.width / 2, shelf.height - 1).commit();
            tryCompare(shelf, "shown", true);
            tryCompare(shelf, "shown", false, 3000);
            tryCompare(shelf, "hidden", true);
        }

        // The dock on the desktop always shows, and tells of the pointer and
        // fingers on it.
        function test_desktopDock() {
            verify(shelf.shown);
            verify(!shelf.pointerOn);
            const p = iconPoint(2);
            mouseMove(shelf, p.x, p.y);
            tryCompare(shelf, "pointerOn", true);
            mouseMove(shelf, 5, 5);
            tryCompare(shelf, "pointerOn", false);
            touched.clear();
            const touch = touchEvent(shelf);
            touch.press(0, shelf, p.x, p.y).commit();
            touch.release(0, shelf, p.x, p.y).commit();
            compare(touched.count, 1);
            verify(shelf.shown);
        }

        // Until its picture is there an icon shows a letter: the dock comes
        // in once every icon has its own (Entrance).
        function test_loadedOnceTheIconsHavePictures() {
            verify(shelf.loaded); // no app here has a picture
            const picture = Apps.entry("alder.desktop").icon;
            verify(picture !== "");
            apps.append({ name: "Alder", iconName: picture, running: false, active: false, launching: false,
                          firstUnpinned: false });
            verify(!shelf.loaded);
            tryCompare(shelf, "loaded", true);
        }

        // Settings' Always Visible: in front for as long as windows show, and
        // the one on the desktop is all there is without.
        function test_frontAlways() {
            shelf.front = true;
            shelf.always = true;
            verify(!shelf.shown);
            shelf.mode = DockShelf.Behind;
            verify(shelf.shown);
            const p = iconPoint(2);
            mouseMove(shelf, p.x, p.y);
            mouseMove(shelf, 5, 5);
            wait(shelf.hideDelay + 200);
            verify(shelf.shown);
            // An app from the home screen: the one under it makes the room.
            shelf.always = false;
            verify(!shelf.shown);
            shelf.mode = DockShelf.Rest;
            shelf.always = true;
            tryCompare(shelf, "hidden", true);
        }

        // Hidden: the one on the desktop is away, but for an app that is
        // dragged to it.
        function test_awayFromTheDesktop() {
            shelf.away = true;
            verify(!shelf.shown);
            tryCompare(shelf, "hidden", true);
            shelf.dropKey = "gorse.desktop";
            shelf.dropX = 0;
            shelf.dropTarget = true;
            verify(shelf.shown);
            tryVerify(() => Math.abs(shelf.shelfRect.y - shelf.headroom) < 0.01);
            verify(shelf.gapAt >= 0);
            shelf.dropTarget = false;
            tryCompare(shelf, "hidden", true);
            shelf.away = false;
            verify(shelf.shown);
        }

        // One dock is seen at a time: the one on the desktop is not drawn
        // while the one in front is where it is, and is back at once. It
        // knows the pointer all the while, which keeps the other in front.
        function test_replacedByTheOneInFront() {
            verify(shelf.inPlace);
            const p = iconPoint(1);
            mouseMove(shelf, p.x, p.y);
            tryCompare(shelf, "pointerOn", true);
            shelf.replaced = true;
            verify(shelf.hidden);
            verify(shelf.pointerOn);
            shelf.replaced = false;
            verify(!shelf.hidden && shelf.inPlace);
        }

        // The one in front is in place once it has come all the way.
        function test_inPlaceOnceItHasComeUp() {
            shelf.front = true;
            shelf.mode = DockShelf.Hide;
            tryCompare(shelf, "hidden", true);
            verify(!shelf.inPlace);
            mouseMove(shelf, shelf.width / 2, shelf.height - 1);
            tryCompare(shelf, "shown", true);
            verify(!shelf.inPlace);
            tryCompare(shelf, "inPlace", true);
            compare(shelf.shelfRect.y, shelf.headroom);
            mouseMove(shelf, 5, 5);
            tryCompare(shelf, "shown", false);
            verify(!shelf.inPlace);
        }

        // With nothing else there, the one in front comes up at the edge.
        function test_hiddenComesUpOnTheEmptyDesktop() {
            shelf.front = true;
            shelf.mode = DockShelf.Hide;
            tryCompare(shelf, "hidden", true);
            shelf.revealHeight = 12;
            mouseMove(shelf, shelf.width / 2, shelf.height - 11);
            tryCompare(shelf, "shown", true);
            mouseMove(shelf, 5, 5);
            tryCompare(shelf, "shown", false);
            shelf.revealHeight = 2;
        }

        // Hidden, the one that comes up is the only dock on the home screen:
        // an app is dragged out of it too, while that is arranged.
        function test_hiddenIsDraggedFromTheFront() {
            shelf.front = true;
            shelf.mode = DockShelf.Hide;
            mouseMove(shelf, shelf.width / 2, shelf.height - 1);
            tryCompare(shelf, "revealed", true);
            settle();
            dragFrom(1, Qt.point(iconPoint(1).x, 5));
            compare(shelf.dragKey, "birch.desktop");
            wait(shelf.hideDelay + 200);
            verify(shelf.shown);
            mouseRelease(shelf, iconPoint(1).x, 5);
            tryCompare(takenOut, "count", 1);
            compare(takenOut.signalArguments[0][0], "birch.desktop");
            tryCompare(shelf, "revealed", false);
        }

        // Grow Under the Pointer, off: the icons keep their size, and the
        // names still show.
        function test_doesNotGrow() {
            shelf.magnification = 1;
            settle();
            const p = iconPoint(2);
            mouseMove(shelf, p.x, p.y);
            tryCompare(shelf, "grow", 1);
            compare(shelf.scaleAt(2), 1);
            compare(shelf.hoveredIndex, 2);
            compare(shelf.grownSize, shelf.iconSize);
        }

        function test_anotherSize() {
            shelf.iconSize = 60;
            settle();
            compare(shelf.shelfHeight, 60 + 2 * shelf.padding);
            const p = iconPoint(1);
            mouseClick(shelf, p.x, p.y);
            compare(activated.count, 1);
            compare(activated.signalArguments[0][0], 1);
        }

        function test_emptyDock() {
            apps.clear();
            verify(shelf.loaded);
            compare(shelf.count, 0);
            compare(shelf.dividerIndex, -1);
            // Still a shelf, one icon wide, once the row is laid out again.
            tryVerify(() => Math.abs(shelf.shelfRect.width - (40 + 2 * shelf.padding)) < 0.01);
        }
    }
}
