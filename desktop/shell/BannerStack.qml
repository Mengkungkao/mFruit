// The banners, one under the other, newest on top: each slides in from
// beyond the right edge and out the same way, and the others slide up to
// fill the space. It shows the model it is given (Notifications.banners, or
// a test's ListModel with the same roles).
//
// The model drops a banner when its time is up, at once. Here a card takes
// its place, with a copy of what it says: it stays while the pointer is over
// the banners, so that nothing moves away from under it, and then slides
// out. What the person does takes effect at once. A banner that comes again
// with the same ID keeps its card.
//
// At most `most` show; the others wait, out of sight, and come when there is
// room. While `covered` none show, and all but the critical ones are put
// away: Notification Centre, which covers them, has them.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Item {
    id: stack

    property alias model: source.model
    property int most: 3
    property bool covered: false
    // Whether it can be seen yet: the first one slides in from then on.
    property bool ready: true
    // Where the cards are, and how far they slide to be out of sight.
    property real cardWidth: 360
    property real slideDistance: cardWidth + Theme.space.xl
    property Item backdrop: null
    property point origin: Qt.point(0, 0)

    // Newest first.
    property var cards: []
    // Whether any is to be seen, or still slides out.
    property bool busy: false
    // How tall it is, for the window to be: enough for every card where it is
    // and where it goes.
    property real extent: 0
    // The cards that stay, for the window's input region; empty for none.
    property rect inputRect: Qt.rect(0, 0, 0, 0)
    readonly property alias hovered: hover.hovered

    signal arrived(int notificationId, string summary)
    signal activated(int notificationId, bool hasDefault)
    signal putAway(int notificationId)
    signal actionChosen(int notificationId, string key)

    function cardFor(id: int): var {
        return cards.find(one => one.notificationId === id && !one.leaving) ?? null;
    }

    function add(row: var) {
        let card = cardFor(row.notificationId);
        const others = cards.filter(one => one !== card);
        const says = {};
        for (const name of ["appName", "summary", "body", "image", "iconName", "actions", "hasDefault", "critical"])
            says[name] = row[name];
        if (card === null)
            card = cardComponent.createObject(stack, Object.assign({ notificationId: row.notificationId }, says));
        else
            Object.assign(card, says);
        card.dropped = false;
        // After the row before it; the newest is on top.
        const before = row.index > 0 ? source.itemAt(row.index - 1) : null;
        const at = before ? others.findIndex(one => one.notificationId === (before as SourceRow).notificationId) + 1 : 0;
        others.splice(at, 0, card);
        cards = others;
        arrived(row.notificationId, row.summary);
        later();
    }
    function drop(id: int) {
        const card = cardFor(id);
        if (card)
            card.dropped = true;
        later();
    }
    // The person put it away: it goes whatever the pointer is over.
    function leave(card: var) {
        card.leaving = true;
        later();
    }
    function forget(card: var) {
        if (!card.leaving)
            return;
        cards = cards.filter(one => one !== card);
        card.destroy();
        later();
    }
    // One ID that leaves and comes back is two changes: both are in first.
    function later() {
        Qt.callLater(arrange);
    }
    function arrange() {
        if (covered) {
            for (const card of cards.filter(one => !one.leaving && !one.dropped && !one.critical))
                putAway(card.notificationId);
        }
        let y = 0;
        let bottom = 0;
        let shown = 0;
        let any = false;
        for (const card of cards) {
            if (card.dropped && (!hovered || covered))
                card.leaving = true;
            const wanted = !card.leaving && !covered && shown < most;
            if (wanted) {
                // One that comes in is in its place already.
                card.place(y);
                y += card.height + Theme.space.xs;
                bottom = y - Theme.space.xs;
                ++shown;
                any = true;
            }
            card.wanted = wanted;
            if (!card.away)
                any = true;
        }
        inputRect = shown > 0 ? Qt.rect(0, 0, cardWidth, bottom) : Qt.rect(0, 0, 0, 0);
        let tallest = bottom;
        for (const card of cards) {
            if (!card.away)
                tallest = Math.max(tallest, card.y + card.height);
        }
        extent = tallest;
        busy = any;
        // Gone before it could be seen.
        for (const card of cards.filter(one => one.leaving && one.away))
            forget(card);
    }

    width: cardWidth
    height: extent

    onCoveredChanged: later()
    onReadyChanged: later()
    onHoveredChanged: later()

    // The pointer is over the banners, the gaps between them or a close
    // button on a corner. On the stack itself: the cards, over anything
    // beside them, would keep the pointer from it.
    HoverHandler {
        id: hover

        enabled: stack.inputRect.height > 0
        margin: Theme.space.xs
    }

    component SourceRow: Item {
        required property int index
        required property int notificationId
        required property string appName
        required property string summary
        required property string body
        required property string image
        required property string iconName
        required property var actions
        required property bool hasDefault
        required property int urgency
        readonly property bool critical: urgency >= 2
    }

    Repeater {
        id: source

        delegate: SourceRow {
            id: row

            Component.onCompleted: stack.add(row)
            Component.onDestruction: stack.drop(notificationId)
        }
    }

    Component {
        id: cardComponent

        BannerCard {
            id: card

            required property int notificationId
            property bool hasDefault: false
            // The model has let it go; and it is on its way out.
            property bool dropped: false
            property bool leaving: false
            property bool wanted: false
            property bool moves: false

            function place(to: real) {
                moves = !away;
                y = to;
                moves = true;
            }

            width: stack.cardWidth
            height: implicitHeight
            slideDistance: stack.slideDistance
            shown: false
            closeText: qsTr("Close")
            backdrop: stack.backdrop
            backdropOffset: Qt.point(stack.origin.x + x, stack.origin.y + y)

            Behavior on y {
                enabled: card.moves && !Theme.reduceMotion
                Spring {
                    preset: Theme.motion.smooth
                }
            }

            // Not before the window shows, or the slide would be over.
            readonly property bool showsNow: wanted && stack.ready
            onShowsNowChanged: {
                if (showsNow)
                    show();
                else
                    shown = false;
            }
            onAwayChanged: stack.later()
            onHeightChanged: stack.later()

            onClicked: {
                stack.activated(notificationId, hasDefault);
                stack.leave(card);
            }
            onDismissed: {
                stack.putAway(notificationId);
                stack.leave(card);
            }
            onActionChosen: key => {
                stack.actionChosen(notificationId, key);
                stack.leave(card);
            }
        }
    }
}
