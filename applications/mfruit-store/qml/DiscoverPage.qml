// What mFruit Store shows first: large cards of a few apps, and some more under
// titles, as Store.discover has them.
//
// Keys: the arrows go from app to app, over the cards and the titles too, and
// up from the cards to the search field; Enter opens an app, Space presses its
// button, and Tab goes to See All.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

ListView {
    id: page

    required property Store store
    // Of apps, as in the other lists; and of cards.
    required property int columns
    readonly property int cardColumns: columns === 1 ? 1 : columns === 4 ? 3 : 2
    readonly property int cardCount: Math.min(store.discover.cards.length, Math.max(2, cardColumns))
    // Where the keyboard is: in which of the rows, -1 for the cards, and on
    // which app there; -1 for nowhere yet.
    property int row: -1
    property int at: -1
    readonly property var hues: ({
        blue: Theme.color.blue,
        green: Theme.color.green,
        indigo: Theme.color.indigo,
        orange: Theme.color.orange,
        pink: Theme.color.pink,
        purple: Theme.color.purple,
        red: Theme.color.red,
        teal: Theme.color.teal
    })

    signal opened(string appId)
    signal categoryWanted(string id)
    // Up from the first of it.
    signal exited()

    // The keyboard comes here, where it was or to the first app.
    function enter() {
        if (at < 0) {
            row = cardCount > 0 ? -1 : 0;
            at = 0;
        }
        forceActiveFocus();
        show();
    }

    // From its top, with the keyboard nowhere.
    function reset() {
        row = -1;
        at = -1;
        positionViewAtBeginning();
    }

    function apps(where) {
        return where < 0 ? store.discover.cardApps : store.discover.rows[where].apps;
    }

    function columnsOf(where) {
        return where < 0 ? cardColumns : columns;
    }

    function countOf(where) {
        return where < 0 ? cardCount : Math.min(apps(where).count, columns === 1 ? 3 : 2 * columns);
    }

    function openAt(where, index) {
        row = where;
        at = index;
        opened(apps(where).idAt(index));
    }

    function step(by) {
        if (at + by >= 0 && at + by < countOf(row))
            at += by;
        show();
    }

    // A line down or up, and past the last or first one to the next or last
    // row, to what is below or above there.
    function line(by) {
        const across = columnsOf(row);
        const next = at + by * across;
        const lines = Math.ceil(countOf(row) / across);
        const target = Math.floor(at / across) + by;
        if (target >= 0 && target < lines) {
            at = Math.min(next, countOf(row) - 1);
        } else {
            const other = row + by;
            if (other < (cardCount > 0 ? -1 : 0)) {
                reset();
                exited();
                return;
            }
            if (other < count) {
                const there = columnsOf(other);
                const column = Math.floor((at % across + 0.5) * there / across);
                const first = by > 0 ? 0 : (Math.ceil(countOf(other) / there) - 1) * there;
                at = Math.min(first + column, countOf(other) - 1);
                row = other;
            }
        }
        show();
    }

    // What the keyboard is on is seen, with its title.
    function show() {
        if (row < 0) {
            positionViewAtBeginning();
            return;
        }
        positionViewAtIndex(row, ListView.Contain);
        const cells = itemAtIndex(row) as DiscoverSection;
        if (cells === null || cells.height <= height)
            return;
        // A row that is higher than the page: the app.
        const top = cells.y + cells.height - Theme.space.md
                    - (Math.ceil(cells.shown / columns) - Math.floor(at / columns)) * cells.cellHeight;
        if (top < contentY)
            contentY = Math.max(originY, top);
        else if (top + cells.cellHeight > contentY + height)
            contentY = top + cells.cellHeight - height;
    }

    model: store.discover.rows
    currentIndex: -1
    keyNavigationEnabled: false
    boundsBehavior: Flickable.StopAtBounds
    clip: true
    bottomMargin: Theme.space.md
    // The next row is ready before it is seen.
    cacheBuffer: 320

    // Cards that go under each other push the page up. That is no scrolling:
    // a page at its top stays there.
    property bool atTop: true
    property real cardsHeight: -1
    onContentYChanged: {
        if (headerItem !== null && headerItem.height === cardsHeight)
            atTop = contentY <= originY + 1;
    }
    function followCards() {
        cardsHeight = headerItem.height;
        if (atTop)
            positionViewAtBeginning();
    }

    // Fewer beside each other, or other apps.
    onColumnsChanged: at = Math.min(at, countOf(row) - 1)
    onModelChanged: reset()

    Keys.onLeftPressed: step(-1)
    Keys.onRightPressed: step(1)
    Keys.onUpPressed: line(-1)
    Keys.onDownPressed: line(1)
    Keys.onReturnPressed: openAt(row, at)
    Keys.onEnterPressed: openAt(row, at)
    Keys.onSpacePressed: {
        if (row < 0)
            openAt(row, at);
        else
            (itemAtIndex(row) as DiscoverSection)?.act(at);
    }

    header: Item {
        id: cards

        readonly property real cardWidth: (width - 2 * Theme.space.xs - (page.cardColumns - 1) * Theme.space.sm)
                                          / page.cardColumns
        readonly property int lines: Math.ceil(page.cardCount / page.cardColumns)

        width: page.width
        onHeightChanged: Qt.callLater(page.followCards)
        // Room above, for the ring of the keyboard.
        height: lines === 0 ? 0 : Theme.space.xxs + lines * (160 + Theme.space.sm) + Theme.space.xs

        Repeater {
            model: page.store.discover.cardApps

            // What the model says; a button has an icon of its own.
            Item {
                id: place

                required property int index
                required property string name
                required property url icon
                readonly property var words: page.store.discover.cards[index]

                x: Theme.space.xs + index % page.cardColumns * (width + Theme.space.sm)
                y: Theme.space.xxs + Math.floor(index / page.cardColumns) * (height + Theme.space.sm)
                width: cards.cardWidth
                height: 160
                visible: index < page.cardCount

                DiscoverCard {
                    objectName: "card-" + place.index

                    anchors.fill: parent
                    current: page.activeFocus && page.row < 0 && page.at === place.index
                    text: place.name
                    iconSource: place.icon
                    heading: place.words?.heading ?? ""
                    detail: place.words?.text ?? ""
                    hue: page.hues[place.words?.color] ?? Theme.color.indigo
                    onClicked: page.openAt(-1, place.index)
                }
            }
        }
    }

    delegate: DiscoverSection {
        required property var modelData
        required property int index

        objectName: "section-" + index
        width: page.width
        title: modelData.title
        category: modelData.category
        apps: modelData.apps
        columns: page.columns
        current: page.activeFocus && page.row === index ? page.at : -1
        onOpened: at => page.openAt(index, at)
        onGot: appId => page.store.get(appId)
        onCancelled: appId => page.store.cancel(appId)
        onLaunched: appId => page.store.open(appId)
        onAllWanted: page.categoryWanted(category)
    }
}
