// One notification as a card: MFruit's NotificationBanner with the
// notification server's values: the app's picture or icon, red for a
// critical one, and how many more a stack has. The banners and Notification
// Centre both show it.
import QtQuick
import MFruit
import MFruit.Shell

NotificationBanner {
    id: card

    property string summary: ""
    // A picture (image:// or file:), or an icon theme name, or neither.
    property string image: ""
    property string iconName: ""
    // When it came, as words.
    property string timeText: qsTr("now")
    property bool critical: false
    // How many more notifications are behind this one, in a stack.
    property int more: 0

    title: summary
    time: timeText
    note: more === 1 ? qsTr("1 more notification") : more > 1 ? qsTr("%1 more notifications").arg(more) : ""
    glyph: "bell"
    iconColor: critical ? Theme.color.red : Theme.color.gray
    iconSource: image !== "" ? image : iconName !== "" ? Icons.url(iconName) : ""
    closable: true
    closeText: qsTr("Clear")
}
