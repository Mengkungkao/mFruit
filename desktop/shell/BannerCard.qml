// One notification as a card: the app's icon and name, a title and up to two
// lines of text (MFruit's NotificationBanner), and under it the app's
// actions as buttons. Banners and Notification Centre both show them. It
// shows the values it is given and says what the person did through its
// signals.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

Item {
    id: card

    property string appName: ""
    property string summary: ""
    property string body: ""
    // A picture (image:// or file:), or an icon theme name, or neither.
    property string image: ""
    property string iconName: ""
    // {key, label} for each action but "default".
    property var actions: []
    // When it came, as words.
    property string timeText: qsTr("now")
    property bool critical: false
    // A close button on the corner, for Notification Centre.
    property bool closable: false
    // Slides down into place when it appears.
    property bool slidesIn: true
    property Item backdrop: null
    property point backdropOffset: Qt.point(0, 0)

    signal clicked
    signal dismissed
    signal actionChosen(string key)
    signal closeClicked

    implicitWidth: banner.implicitWidth
    implicitHeight: banner.height + (buttons.visible ? buttons.height + Theme.space.xs : 0)

    NotificationBanner {
        id: banner
        objectName: "banner"

        width: card.width
        appName: card.appName
        time: card.timeText
        title: card.summary
        body: card.body
        glyph: "bell"
        iconColor: card.critical ? Theme.color.red : Theme.color.gray
        iconSource: card.image !== "" ? card.image : card.iconName !== "" ? Icons.url(card.iconName) : ""
        shown: !card.slidesIn
        backdrop: card.backdrop
        backdropOffset: card.backdropOffset
        onClicked: card.clicked()
        onDismissed: card.dismissed()

        Component.onCompleted: {
            if (card.slidesIn)
                show();
        }
    }

    Row {
        id: buttons

        y: banner.height + Theme.space.xs
        anchors.right: parent.right
        spacing: Theme.space.xs
        visible: card.actions.length > 0

        Repeater {
            model: card.actions.slice(0, 3)

            delegate: Rectangle {
                id: button

                required property var modelData

                width: Math.max(72, label.implicitWidth + 2 * Theme.space.md)
                height: 32
                radius: Theme.radius.pill
                color: area.pressed ? Theme.color.fill : Theme.color.tertiaryBackground
                border.width: 1
                border.color: Theme.color.separator

                Accessible.role: Accessible.Button
                Accessible.name: modelData.label

                Label {
                    id: label

                    anchors.centerIn: parent
                    textStyle: Theme.type.subheadline
                    emphasized: true
                    text: button.modelData.label
                }
                MouseArea {
                    id: area

                    anchors.fill: parent
                    onClicked: card.actionChosen(button.modelData.key)
                }
            }
        }
    }

    Rectangle {
        objectName: "closeButton"

        x: -Theme.space.xs
        y: -Theme.space.xs
        width: 24
        height: 24
        radius: Theme.radius.pill
        color: Theme.color.tertiaryBackground
        border.width: 1
        border.color: Theme.color.separator
        visible: card.closable

        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Clear")

        Glyph {
            anchors.centerIn: parent
            name: "xmark"
            size: 12
            color: Theme.color.label
        }
        MouseArea {
            anchors.fill: parent
            anchors.margins: -4
            onClicked: card.closeClicked()
        }
    }
}
