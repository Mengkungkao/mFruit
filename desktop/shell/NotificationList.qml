// The notifications that came, newest first and grouped by app, under a
// title with Clear All. An app with one shows its card; an app with more
// shows a stack, its newest on top: a click opens it into all of its cards
// under the app's name, with Show Less to close it and Clear for the whole
// group. A card under the pointer has a close button, and a swipe to the
// right clears it too; on a stack, both clear the group. With none, it says
// so.
//
// It shows the model it is given (Notifications, or a test's ListModel with
// the same roles) and says what the person did through its signals;
// NotificationCentre.qml does it. The model's order is by time: `entries`
// has what the view shows, the groups' rows together, and changes only where
// they do, so the rest stays in place and moves smoothly.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Item {
    id: list

    property alias model: source.model
    property bool doNotDisturb: false
    // The time, for which are today's, and how it is written
    // (Qt.formatTime).
    property date now: new Date()
    property string timeFormat: "HH:mm"
    property Item backdrop: null
    property point origin: Qt.point(0, 0)
    // How many notifications there are.
    readonly property alias count: source.count
    // The apps whose stacks are open.
    property var openApps: []

    signal activated(int notificationId, bool hasDefault)
    signal dismissRequested(int notificationId)
    signal actionChosen(int notificationId, string key)
    signal clearRequested

    // Today's at their time, older ones by their date.
    function when(time: date): string {
        if (time.toDateString() === list.now.toDateString())
            return Qt.formatTime(time, list.timeFormat);
        return Qt.formatDate(time, Qt.locale().dateFormat(Locale.ShortFormat));
    }

    function expand(app: string) {
        openApps = openApps.concat([app]);
        arrange();
    }
    function showLess(app: string) {
        openApps = openApps.filter(one => one !== app);
        arrange();
    }
    // Every stack closed.
    function collapse() {
        openApps = [];
        arrange();
    }
    function clearApp(app: string) {
        // The IDs first: each one that goes changes the model.
        const ids = rows().filter(row => row.appName === app).map(row => row.notificationId);
        for (const id of ids)
            dismissRequested(id);
    }

    function rows(): list<SourceRow> {
        const found = [];
        for (let i = 0; i < source.count; ++i) {
            const row = source.itemAt(i) as SourceRow;
            if (row)
                found.push(row);
        }
        return found;
    }

    function arrange() {
        const groups = new Map();
        for (const row of rows()) {
            if (!groups.has(row.appName))
                groups.set(row.appName, []);
            groups.get(row.appName).push(row);
        }
        // A group down to one is a card again, and comes back as a stack.
        const still = openApps.filter(app => (groups.get(app)?.length ?? 0) > 1);
        if (still.length !== openApps.length)
            openApps = still;

        const next = [];
        for (const [app, members] of groups) {
            const open = openApps.includes(app);
            if (open)
                next.push(entry("app:" + app, members[0], 0, true));
            for (const row of open ? members : members.slice(0, 1))
                next.push(entry("#" + row.notificationId, row, open ? 0 : members.length - 1, false));
        }
        const keys = new Set(next.map(one => one.key));
        for (let i = entries.count - 1; i >= 0; --i) {
            if (!keys.has(entries.get(i).key))
                entries.remove(i);
        }
        next.forEach((one, i) => {
            let at = i;
            while (at < entries.count && entries.get(at).key !== one.key)
                ++at;
            if (at === entries.count)
                entries.insert(i, one);
            else {
                if (at !== i)
                    entries.move(at, i, 1);
                entries.set(i, one);
            }
        });
    }
    // A row of the view. ListModel keeps no lists as they are: the actions
    // go as text.
    function entry(key: string, row: SourceRow, more: int, heads: bool): var {
        return {
            key: key, heads: heads, more: more, notificationId: row.notificationId, appName: row.appName,
            summary: row.summary, body: row.body, image: row.image, iconName: row.iconName,
            actionsText: JSON.stringify(row.actions), hasDefault: row.hasDefault, urgency: row.urgency, time: row.time
        };
    }

    component SourceRow: Item {
        required property int notificationId
        required property string appName
        required property string summary
        required property string body
        required property string image
        required property string iconName
        required property var actions
        required property bool hasDefault
        required property int urgency
        required property date time
    }

    // A small button with words on it.
    component WordButton: Rectangle {
        id: word

        property string text: ""

        signal clicked

        width: wordLabel.implicitWidth + 2 * Theme.space.sm
        height: Math.max(24, wordLabel.implicitHeight + Theme.space.xs)
        radius: Theme.radius.pill
        color: wordArea.pressed ? Theme.color.fill : Theme.color.tertiaryFill

        Accessible.role: Accessible.Button
        Accessible.name: text
        Accessible.onPressAction: clicked()

        Label {
            id: wordLabel

            anchors.centerIn: parent
            textStyle: Theme.type.footnote
            emphasized: true
            text: word.text
        }
        MouseArea {
            id: wordArea

            anchors.fill: parent
            onClicked: word.clicked()
        }
    }

    Repeater {
        id: source

        delegate: SourceRow {}
        // One that is replaced leaves and comes back: both are in first.
        onItemAdded: Qt.callLater(list.arrange)
        onItemRemoved: Qt.callLater(list.arrange)
    }

    ListModel {
        id: entries
    }

    Item {
        id: header

        x: Theme.space.md
        y: Theme.space.sm
        width: parent.width - 2 * Theme.space.md
        height: Math.max(title.implicitHeight, clear.height)

        Label {
            id: title

            anchors.verticalCenter: parent.verticalCenter
            textStyle: Theme.type.headline
            text: qsTr("Notifications")
        }
        WordButton {
            id: clear
            objectName: "clearAll"

            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            visible: list.count > 0
            text: qsTr("Clear All")
            onClicked: list.clearRequested()
        }
    }

    Column {
        objectName: "empty"

        anchors.centerIn: parent
        width: parent.width - 2 * Theme.space.xl
        spacing: Theme.space.xs
        visible: list.count === 0

        Glyph {
            anchors.horizontalCenter: parent.horizontalCenter
            name: "bell"
            size: 40
            color: Theme.color.secondaryLabel
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            textStyle: Theme.type.headline
            color: Theme.color.secondaryLabel
            text: qsTr("No Notifications")
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            visible: list.doNotDisturb
            textStyle: Theme.type.footnote
            color: Theme.color.secondaryLabel
            wrapMode: Text.WordWrap
            text: qsTr("Do Not Disturb is on.")
        }
    }

    ListView {
        id: cards
        objectName: "notificationCards"

        y: header.y + header.height + Theme.space.xxs
        width: parent.width
        height: parent.height - y
        clip: true
        spacing: Theme.space.sm
        model: entries
        // Room for the close buttons on the cards' corners, and under the
        // last card.
        topMargin: Theme.space.xs
        bottomMargin: Theme.space.md
        boundsBehavior: Flickable.StopAtBounds

        add: Transition {
            NumberAnimation {
                property: "opacity"
                from: 0
                to: 1
                duration: Theme.motion.fade
            }
        }
        remove: Transition {
            NumberAnimation {
                property: "opacity"
                to: 0
                duration: Theme.motion.fade
            }
        }
        // The rest move up or down. Opacity too: this may cut a fade in short.
        displaced: Transition {
            NumberAnimation {
                property: "y"
                duration: Theme.reduceMotion ? 0 : Theme.motion.fade
                easing.type: Easing.OutCubic
            }
            NumberAnimation {
                property: "opacity"
                to: 1
                duration: Theme.motion.fade
            }
        }

        delegate: Item {
            id: cell

            // The head of an open group, not a card.
            required property bool heads
            required property int more
            required property int notificationId
            required property string appName
            required property string summary
            required property string body
            required property string image
            required property string iconName
            required property string actionsText
            required property bool hasDefault
            required property int urgency
            required property date time
            readonly property alias card: card
            // The edges of the cards behind this one, under it.
            readonly property int layers: Math.min(2, more)
            readonly property int peek: 7

            width: cards.width
            height: heads ? groupHeader.height : card.height + layers * peek

            Item {
                id: groupHeader

                x: Theme.space.md
                width: parent.width - 2 * Theme.space.md
                height: Math.max(name.implicitHeight, less.height)
                visible: cell.heads

                Label {
                    id: name

                    anchors.verticalCenter: parent.verticalCenter
                    width: less.x - Theme.space.xs
                    textStyle: Theme.type.subheadline
                    emphasized: true
                    elide: Text.ElideRight
                    text: cell.appName
                }
                WordButton {
                    id: less
                    objectName: "showLess"

                    anchors.verticalCenter: parent.verticalCenter
                    x: clearGroup.x - width - Theme.space.xs
                    text: qsTr("Show Less")
                    onClicked: list.showLess(cell.appName)
                }
                WordButton {
                    id: clearGroup
                    objectName: "clearGroup"

                    anchors.verticalCenter: parent.verticalCenter
                    anchors.right: parent.right
                    text: qsTr("Clear")
                    onClicked: list.clearApp(cell.appName)
                }
            }

            Repeater {
                model: cell.heads ? 0 : cell.layers

                // The furthest back first.
                delegate: MaterialRect {
                    required property int index
                    readonly property int depth: cell.layers - index

                    objectName: "behind" + depth
                    x: card.x + depth * Theme.space.sm
                    y: depth * cell.peek
                    width: card.width - 2 * depth * Theme.space.sm
                    height: card.height
                    visible: !card.away
                    radius: Theme.radius.panel
                    material: Theme.material.thick
                    backdrop: list.backdrop
                    backdropOffset: Qt.point(card.backdropOffset.x - card.x + x, card.backdropOffset.y + y)

                    // A little darker, the further back.
                    Rectangle {
                        anchors.fill: parent
                        radius: parent.radius
                        color: Theme.color.tertiaryFill
                        opacity: 0.6 * parent.depth
                    }
                }
            }

            BannerCard {
                id: card

                x: Theme.space.sm
                width: cards.width - 2 * Theme.space.sm
                height: implicitHeight
                visible: !cell.heads
                raised: false
                appName: cell.appName
                summary: cell.summary
                body: cell.body
                image: cell.image
                iconName: cell.iconName
                // A stack opens first.
                actions: cell.more > 0 ? [] : JSON.parse(cell.actionsText)
                more: cell.more
                critical: cell.urgency >= 2
                timeText: list.when(cell.time)
                backdrop: list.backdrop
                backdropOffset: Qt.point(list.origin.x + x, list.origin.y + cards.y + cell.y - cards.contentY)

                onClicked: {
                    if (cell.more > 0)
                        list.expand(cell.appName);
                    else
                        list.activated(cell.notificationId, cell.hasDefault);
                }
                onDismissed: {
                    if (cell.more > 0)
                        list.clearApp(cell.appName);
                    else
                        list.dismissRequested(cell.notificationId);
                }
                onActionChosen: key => list.actionChosen(cell.notificationId, key)
            }
        }
    }
}
