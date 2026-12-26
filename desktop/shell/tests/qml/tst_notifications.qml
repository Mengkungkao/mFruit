// Notification Centre's list with the real notification server (without
// D-Bus): empty, newest first, a tap does the default action, the close
// button and Clear All, and an app's own actions as buttons; and a banner
// that slides in stays until the server takes it away.
import QtQuick
import QtTest
import MFruit
import MFruit.Shell
import "../.."

Item {
    width: 460
    height: 600

    Component {
        id: bannerCard

        BannerCard {
            width: 380
            appName: "Test"
            summary: "Slides in"
        }
    }

    NotificationList {
        id: list

        x: 20
        y: 20
        width: 420
        height: 560
        model: Notifications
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

        function init() {
            Notifications.clear();
            for (const spy of [activated, dismissing, action, clearing])
                spy.clear();
        }

        function send(summary, actions) {
            return Notifications.notify("Test", 0, "", summary, "Body of " + summary, actions ?? [], {}, 0);
        }

        function card(index) {
            const cards = findChild(list, "notificationCards");
            cards.forceLayout();
            return cards.itemAtIndex(index);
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
            list.doNotDisturb = true;
            list.doNotDisturb = false;
        }

        function test_2_newest_first() {
            send("First");
            send("Second");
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
            list.now = c.time;
            list.timeFormat = "HH:mm";
            compare(c.timeText, Qt.formatTime(c.time, "HH:mm"));
            list.timeFormat = "h:mm AP";
            compare(c.timeText, Qt.formatTime(c.time, "h:mm AP"));
            const tomorrow = new Date(c.time);
            tomorrow.setDate(tomorrow.getDate() + 1);
            list.now = tomorrow;
            compare(c.timeText, Qt.formatDate(c.time, Qt.locale().dateFormat(Locale.ShortFormat)));
            list.timeFormat = regional;
            list.now = new Date();
        }

        function test_5_actions_as_buttons() {
            const id = send("Invite", ["accept", "Accept", "decline", "Decline"]);
            waitForRendering(list);
            const c = card(0);
            compare(c.actions.length, 2);
            // The buttons sit under the card, from the right: Decline is last.
            mouseClick(c, c.width - 40, c.height - 16);
            compare(action.count, 1);
            compare(action.signalArguments[0][0], id);
            compare(action.signalArguments[0][1], "decline");
        }

        function test_6_a_banner_stays_once_it_slid_in() {
            // The server times banners; the card has no timeout of its own
            // and must not go by itself.
            const banner = createTemporaryObject(bannerCard, list, { slidesIn: true });
            const gone = createTemporaryObject(spyComponent, banner, { target: banner, signalName: "dismissed" });
            const inner = findChild(banner, "banner");
            tryVerify(() => Math.abs(inner.card.y) < 0.5, 3000);
            wait(200);
            compare(gone.count, 0);
            verify(inner.shown);
        }

        Component {
            id: spyComponent

            SignalSpy {}
        }
    }
}
