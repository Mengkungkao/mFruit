// Notification Centre's list with the real notification server (without
// D-Bus): empty, newest first, a tap does the default action, the close
// button and Clear All, an app's own actions as buttons, and the apps'
// stacks, which open and close. And the banners (BannerStack) with the same
// server: in from the right edge and out again, three at most, held by the
// pointer, put away by a swipe or the close button.
import QtQuick
import QtTest
import MFruit
import MFruit.Shell
import "../.."

Item {
    width: 900
    height: 600

    NotificationList {
        id: list

        x: 20
        y: 20
        width: 420
        height: 560
        model: Notifications
    }

    BannerStack {
        id: stack

        x: 480
        y: 20
        model: Notifications.banners
        onActivated: (notificationId, hasDefault) => {
            if (hasDefault)
                Notifications.invoke(notificationId, "default");
            else
                Notifications.hideBanner(notificationId);
        }
        onPutAway: notificationId => Notifications.hideBanner(notificationId)
        onActionChosen: (notificationId, key) => Notifications.invoke(notificationId, key)
    }

    TestCase {
        name: "Notifications"
        when: windowShown

        SignalSpy {
            id: activated

            target: list
            signalName: "activated"
        }
        SignalSpy {
            id: dismissing

            target: list
            signalName: "dismissRequested"
        }
        SignalSpy {
            id: action

            target: list
            signalName: "actionChosen"
        }
        SignalSpy {
            id: clearing

            target: list
            signalName: "clearRequested"
        }

        SignalSpy {
            id: bannerAction

            target: stack
            signalName: "actionChosen"
        }

        property bool reducedBefore: false

        function initTestCase() {
            reducedBefore = Theme.reduceMotion;
            Theme.reduceMotion = false;
        }
        function cleanupTestCase() {
            Theme.reduceMotion = reducedBefore;
        }

        function init() {
            Theme.reduceMotion = false;
            stack.covered = false;
            stack.ready = true;
            // Beside everything.
            mouseMove(list.parent, 890, 590);
            Notifications.clear();
            tryCompare(stack, "busy", false);
            tryCompare(list, "count", 0);
            list.collapse();
            for (const spy of [activated, dismissing, action, clearing, bannerAction])
                spy.clear();
        }

        function send(summary, actions, app, hints) {
            return Notifications.notify(app ?? "Test", 0, "", summary, "Body of " + summary, actions ?? [], hints ?? {}, 0);
        }

        // The view takes changes in when it next lays out.
        function cells() {
            wait(0);
            const view = findChild(list, "notificationCards");
            view.forceLayout();
            return Array.from({ length: view.count }, (_, i) => view.itemAtIndex(i));
        }
        function card(index) {
            return cells()[index].card;
        }
        // What the list shows: an app's name for the head of its group.
        function shownRows() {
            return cells().map(cell => cell.heads ? "[" + cell.appName + "]"
                                                   : cell.summary + (cell.more > 0 ? " +" + cell.more : ""));
        }
        // The banners that show or are to, top down.
        function banners() {
            return stack.cards.filter(one => one.shown).map(one => one.summary);
        }
        function inPlace(id) {
            tryVerify(() => stack.cardFor(id) !== null && Math.abs(stack.cardFor(id).card.x) < 0.5, 3000);
            return stack.cardFor(id);
        }
        function swipe(item, by) {
            const y = item.height / 2;
            mousePress(item, 100, y);
            for (let moved = 10; moved <= by; moved += 10)
                mouseMove(item, 100 + moved, y, -1, Qt.LeftButton);
            mouseRelease(item, 100 + by, y);
        }

        function test_0_server() {
            // What the list shows comes from here.
            Notifications.clear();
            const id = send("Hello");
            compare(Notifications.count, 1);
            verify(id > 0);
        }

        function test_1_empty() {
            // init() cleared it; the view takes that in when it next lays out.
            tryCompare(list, "count", 0);
            tryCompare(findChild(list, "clearAll"), "visible", false);
            verify(findChild(list, "empty").visible);
            list.doNotDisturb = true;
            list.doNotDisturb = false;
            send("One");
            tryCompare(findChild(list, "empty"), "visible", false);
        }

        function test_2_newest_first() {
            send("First", [], "Mail");
            send("Second", [], "Chat");
            // The view takes model changes in when it next lays out.
            tryCompare(list, "count", 2);
            compare(card(0).summary, "Second");
            compare(card(1).summary, "First");
            compare(card(0).body, "Body of Second");
            verify(findChild(list, "clearAll").visible);
        }

        function test_3_a_tap_does_the_default() {
            const id = send("Message", ["default", "Open"]);
            waitForRendering(list);
            const c = card(0);
            mouseClick(c, c.width / 2, 30);
            compare(activated.count, 1);
            compare(activated.signalArguments[0][0], id);
            compare(activated.signalArguments[0][1], true);
        }

        function test_4_close_and_clear_all() {
            const id = send("Closable");
            waitForRendering(list);
            const button = findChild(card(0), "closeButton");
            // Only under the pointer.
            verify(!button.visible);
            mouseMove(card(0), 40, 20);
            tryVerify(() => button.visible);
            // On the part that sticks out of the card, too.
            mouseMove(button, 3, 3);
            verify(button.visible);
            mouseClick(button, button.width / 2, button.height / 2);
            compare(dismissing.count, 1);
            compare(dismissing.signalArguments[0][0], id);
            const clear = findChild(list, "clearAll");
            mouseClick(clear, clear.width / 2, clear.height / 2);
            compare(clearing.count, 1);
        }

        // Today's at their time, in 12 or 24 hours as the person chose, and
        // by their date once the day is over.
        function test_6_when() {
            const regional = list.timeFormat;
            send("On time");
            tryCompare(list, "count", 1);
            const c = card(0);
            // The cell has the time, the card its words.
            const came = cells()[0].time;
            list.now = came;
            list.timeFormat = "HH:mm";
            compare(c.timeText, Qt.formatTime(came, "HH:mm"));
            list.timeFormat = "h:mm AP";
            compare(c.timeText, Qt.formatTime(came, "h:mm AP"));
            const tomorrow = new Date(came);
            tomorrow.setDate(tomorrow.getDate() + 1);
            list.now = tomorrow;
            compare(c.timeText, Qt.formatDate(came, Qt.locale().dateFormat(Locale.ShortFormat)));
            list.timeFormat = regional;
            list.now = new Date();
        }

        function test_5_actions_as_buttons() {
            const id = send("Invite", ["accept", "Accept", "decline", "Decline"]);
            waitForRendering(list);
            const c = card(0);
            compare(c.actions.length, 2);
            // In the card, side by side; a click on one is not a click on
            // the card.
            const decline = findChild(c, "action1");
            const corner = decline.mapToItem(c, decline.width, decline.height);
            verify(corner.x <= c.width && corner.y <= c.height, corner);
            verify(decline.mapToItem(c, 0, 0).x > findChild(c, "action0").mapToItem(c, 0, 0).x);
            mouseClick(decline, decline.width / 2, decline.height / 2);
            compare(activated.count, 0);
            compare(action.count, 1);
            compare(action.signalArguments[0][0], id);
            compare(action.signalArguments[0][1], "decline");
        }

        function test_7_a_stack_opens_and_closes() {
            send("Mail 1", [], "Mail");
            send("Chat 1", [], "Chat");
            send("Mail 2", ["reply", "Reply"], "Mail");
            send("Mail 3", ["reply", "Reply"], "Mail");
            tryCompare(list, "count", 4);
            // The app with the newest is first; its newest is on top.
            compare(shownRows(), ["Mail 3 +2", "Chat 1"]);
            const top = card(0);
            verify(findChild(cells()[0], "behind1") !== null && findChild(cells()[0], "behind2") !== null);
            // A stack opens first: no buttons on it.
            compare(top.actions.length, 0);
            mouseClick(top, top.width / 2, 20);
            compare(activated.count, 0);
            compare(shownRows(), ["[Mail]", "Mail 3", "Mail 2", "Mail 1", "Chat 1"]);
            compare(card(1).actions.length, 1);
            // One that comes joins the open group.
            send("Mail 4", [], "Mail");
            compare(shownRows(), ["[Mail]", "Mail 4", "Mail 3", "Mail 2", "Mail 1", "Chat 1"]);
            wait(Theme.motion.fade + 100);
            const less = findChild(cells()[0], "showLess");
            mouseClick(less, less.width / 2, less.height / 2);
            compare(shownRows(), ["Mail 4 +3", "Chat 1"]);
        }

        // One under the other, as tall as they are, also after a stack opened
        // and closed: nothing lies over anything else.
        function test_7_the_cards_do_not_overlap() {
            const apart = () => {
                let bottom = -1;
                for (const cell of cells()) {
                    const tall = cell.heads ? 20 : cell.card.implicitHeight + cell.peek * cell.layers;
                    if (cell.y < bottom + 11.5 && bottom >= 0 || cell.height < tall)
                        return false;
                    bottom = cell.y + cell.height;
                }
                return true;
            };
            send("Mail 1", [], "Mail");
            send("Mail 2", [], "Mail");
            send("Chat", ["a", "Answer"], "Chat");
            tryCompare(list, "count", 3);
            tryVerify(apart, 2000);
            list.expand("Mail");
            tryVerify(apart, 2000);
            send("Mail 3", [], "Mail");
            tryCompare(list, "count", 4);
            tryVerify(apart, 2000);
            list.collapse();
            tryVerify(apart, 2000);
        }

        function test_7_clear_a_group() {
            const ids = [send("Mail 1", [], "Mail"), send("Mail 2", [], "Mail")];
            send("Chat 1", [], "Chat");
            list.expand("Mail");
            compare(shownRows(), ["Chat 1", "[Mail]", "Mail 2", "Mail 1"]);
            wait(Theme.motion.fade + 100);
            const clear = findChild(cells()[1], "clearGroup");
            mouseClick(clear, clear.width / 2, clear.height / 2);
            compare(dismissing.signalArguments.map(one => one[0]), ids.reverse());
        }

        function test_7_a_swipe_clears_a_stack() {
            const ids = [send("Mail 1", [], "Mail"), send("Mail 2", [], "Mail")];
            tryCompare(list, "count", 2);
            waitForRendering(list);
            swipe(card(0), 60);
            compare(dismissing.signalArguments.map(one => one[0]), ids.reverse());
            compare(activated.count, 0);
        }

        function test_7_a_group_of_one_is_a_card() {
            send("Mail 1", [], "Mail");
            const second = send("Mail 2", [], "Mail");
            list.expand("Mail");
            Notifications.dismiss(second);
            tryCompare(list, "count", 1);
            compare(shownRows(), ["Mail 1"]);
            // And a stack again, closed, when another comes.
            send("Mail 3", [], "Mail");
            compare(shownRows(), ["Mail 3 +1"]);
        }

        function test_8_a_banner_slides_in_and_stays() {
            stack.ready = false;
            const id = send("Slides in");
            tryCompare(stack, "busy", true);
            const card = stack.cardFor(id);
            // Out of sight until the window can be seen.
            verify(card.away);
            compare(card.card.x, stack.slideDistance);
            stack.ready = true;
            let between = 0;
            let furthest = stack.slideDistance;
            tryVerify(() => {
                const x = card.card.x;
                if (x > 0.5 && x < stack.slideDistance - 0.5)
                    ++between;
                furthest = Math.min(furthest, x);
                return Math.abs(x) < 0.5;
            }, 3000);
            verify(between > 0);
            // No bounce.
            wait(300);
            verify(Math.min(furthest, card.card.x) > -0.5, furthest);
            // The server times it: it does not go by itself.
            verify(card.shown);
        }

        function test_8_three_at_most_newest_on_top() {
            const ids = ["1", "2", "3", "4"].map(one => send(one));
            tryCompare(stack, "busy", true);
            tryVerify(() => banners().join() === "4,3,2");
            inPlace(ids[3]);
            inPlace(ids[1]);
            const step = stack.cardFor(ids[3]).height + Theme.space.xs;
            compare(stack.inputRect, Qt.rect(0, 0, stack.cardWidth, 3 * step - Theme.space.xs));
            // One goes: the others slide up, and the one that waited comes.
            Notifications.hideBanner(ids[3]);
            tryVerify(() => banners().join() === "3,2,1");
            tryCompare(stack.cardFor(ids[2]), "y", 0);
            tryCompare(stack.cardFor(ids[0]), "y", 2 * step);
            tryVerify(() => stack.cards.length === 3);
        }

        function test_8_the_pointer_holds_a_banner() {
            const id = send("Held");
            tryCompare(stack, "busy", true);
            const card = inPlace(id);
            const button = findChild(card, "closeButton");
            verify(!button.visible);
            mouseMove(card, 100, 30);
            tryCompare(stack, "hovered", true);
            tryVerify(() => button.visible);
            // Its time is up.
            Notifications.hideBanner(id);
            wait(300);
            verify(card.shown);
            tryCompare(card.card, "x", 0);
            // The pointer leaves.
            mouseMove(list.parent, 890, 590);
            tryCompare(card, "shown", false);
            tryCompare(stack, "busy", false);
            compare(stack.cards.length, 0);
            // It stays in Notification Centre.
            compare(Notifications.count, 1);
        }

        function test_8_close_and_swipe_put_it_away() {
            const first = send("Closed");
            const second = send("Swiped");
            tryCompare(stack, "busy", true);
            inPlace(first);
            const card = inPlace(second);
            // Not far enough: it comes back.
            swipe(card, 20);
            verify(card.shown);
            tryCompare(card.card, "x", 0);
            swipe(card, 60);
            verify(!card.shown);
            tryVerify(() => banners().join() === "Closed");
            tryCompare(stack.cardFor(first), "y", 0);
            const other = stack.cardFor(first);
            mouseMove(other, 100, 30);
            const button = findChild(other, "closeButton");
            tryVerify(() => button.visible);
            mouseClick(button, button.width / 2, button.height / 2);
            // At once, although the pointer is over it.
            tryVerify(() => banners().length === 0);
            tryCompare(stack, "busy", false);
            compare(Notifications.count, 2);
            compare(Notifications.banners.rowCount(), 0);
        }

        // The pointer was on a banner that was closed, and has left since: the
        // next one is not held by it.
        function test_8_a_closed_banner_lets_go_of_the_pointer() {
            const first = send("Closed");
            tryCompare(stack, "busy", true);
            const card = inPlace(first);
            mouseMove(card, 100, 30);
            const button = findChild(card, "closeButton");
            tryVerify(() => button.visible);
            mouseClick(button, button.width / 2, button.height / 2);
            tryCompare(stack, "busy", false);
            mouseMove(list.parent, 890, 590);
            const next = send("Next");
            tryCompare(stack, "busy", true);
            inPlace(next);
            compare(stack.hovered, false);
            Notifications.hideBanner(next);
            tryCompare(stack, "busy", false);
        }

        // With nothing moving the pointer: it is gone with the window.
        function test_8_a_hidden_stack_is_not_hovered() {
            const first = send("Under the pointer");
            tryCompare(stack, "busy", true);
            mouseMove(inPlace(first), 100, 30);
            tryCompare(stack, "hovered", true);
            stack.covered = true;
            tryCompare(stack, "busy", false);
            compare(stack.hovered, false);
        }

        function test_8_a_banners_action() {
            const id = send("Invite", ["accept", "Accept", "decline", "Decline"]);
            tryCompare(stack, "busy", true);
            const card = inPlace(id);
            const accept = findChild(card, "action0");
            mouseClick(accept, accept.width / 2, accept.height / 2);
            compare(bannerAction.signalArguments.map(one => [one[0], one[1]]), [[id, "accept"]]);
            tryCompare(stack, "busy", false);
        }

        function test_8_a_replaced_banner_keeps_its_card() {
            const id = send("Before");
            tryCompare(stack, "busy", true);
            const card = inPlace(id);
            Notifications.notify("Test", id, "", "After", "", [], {}, 0);
            tryCompare(card, "summary", "After");
            wait(100);
            verify(card.shown);
            tryCompare(card.card, "x", 0);
            compare(stack.cards.length, 1);
        }

        function test_9_notification_centre_covers_them() {
            send("Plain");
            const urgent = send("Critical", [], "Test", { urgency: 2 });
            tryVerify(() => banners().length === 2);
            stack.covered = true;
            tryVerify(() => banners().length === 0);
            compare(stack.inputRect.height, 0);
            tryCompare(stack, "busy", false);
            // The critical one is back once the panel has closed.
            stack.covered = false;
            tryVerify(() => banners().join() === "Critical");
            inPlace(urgent);
        }

        function test_9_reduced_motion_fades_in_place() {
            Theme.reduceMotion = true;
            const id = send("Fades");
            tryCompare(stack, "busy", true);
            const card = stack.cardFor(id);
            compare(card.card.x, 0);
            tryCompare(card.card, "opacity", 1);
            Notifications.hideBanner(id);
            tryCompare(card, "shown", false);
            compare(card.card.x, 0);
            tryCompare(stack, "busy", false);
        }
    }
}
