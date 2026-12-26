// The notifications that came, newest first, as cards with their time, a
// close button and their actions, under a title with Clear All. With none,
// it says so. It shows the model it is given (Notifications, or a test's
// ListModel with the same roles) and says what the person did through its
// signals; NotificationCentre.qml does it.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Item {
    id: list

    property var model: null
    property bool doNotDisturb: false
    // The time, for which are today's, and how it is written
    // (Qt.formatTime).
    property date now: new Date()
    property string timeFormat: "HH:mm"
    property Item backdrop: null
    property point origin: Qt.point(0, 0)
    readonly property int count: cards.count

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

    // The cards' margins count too: without them the last card is cut off.
    implicitHeight: header.height + Theme.space.sm
                    + Math.max(cards.topMargin + cards.contentHeight + cards.bottomMargin, empty.implicitHeight)

    Item {
        id: header

        width: parent.width
        height: Math.max(title.implicitHeight, clear.height)

        Label {
            id: title

            anchors.verticalCenter: parent.verticalCenter
            textStyle: Theme.type.title3
            emphasized: true
            color: Theme.color.label
            text: qsTr("Notifications")
        }
        Rectangle {
            id: clear
            objectName: "clearAll"

            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: clearLabel.implicitWidth + 2 * Theme.space.sm
            height: 28
            radius: Theme.radius.pill
            color: clearArea.pressed ? Theme.color.fill : Theme.color.tertiaryFill
            visible: cards.count > 0

            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Clear All")

            Label {
                id: clearLabel

                anchors.centerIn: parent
                textStyle: Theme.type.footnote
                emphasized: true
                text: qsTr("Clear All")
            }
            MouseArea {
                id: clearArea

                anchors.fill: parent
                onClicked: list.clearRequested()
            }
        }
    }

    Label {
        id: empty

        y: header.height + Theme.space.xl
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        visible: cards.count === 0
        textStyle: Theme.type.subheadline
        color: Theme.color.secondaryLabel
        wrapMode: Text.WordWrap
        text: list.doNotDisturb ? qsTr("No Notifications\nDo Not Disturb is on.") : qsTr("No Notifications")
    }

    ListView {
        id: cards
        objectName: "notificationCards"

        y: header.height + Theme.space.sm
        width: parent.width
        height: parent.height - y
        clip: true
        spacing: Theme.space.sm
        model: list.model
        // Room for the close buttons on the cards' corners, and for the
        // last card's shadow.
        topMargin: Theme.space.xs
        leftMargin: Theme.space.xs
        bottomMargin: Theme.space.sm
        boundsBehavior: Flickable.StopAtBounds

        delegate: BannerCard {
            id: card

            required appName
            required summary
            required body
            required image
            required iconName
            required actions
            required property int notificationId
            required property bool hasDefault
            required property int urgency
            required property date time

            width: cards.width - Theme.space.xs
            slidesIn: false
            closable: true
            critical: urgency >= 2
            timeText: list.when(card.time)
            backdrop: list.backdrop
            backdropOffset: Qt.point(list.origin.x + x, list.origin.y + cards.y + y - cards.contentY)

            onClicked: list.activated(notificationId, hasDefault)
            onCloseClicked: list.dismissRequested(notificationId)
            onDismissed: list.dismissRequested(notificationId)
            onActionChosen: key => list.actionChosen(notificationId, key)
        }
    }
}
