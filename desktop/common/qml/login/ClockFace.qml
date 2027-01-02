// The date and under it the time in large letters, on the login screen and the lock
// screen:
//
//     ClockFace { shortSide: Math.min(screen.width, screen.height) }
//
// The time follows the person's language, without seconds, and is kept to the
// minute by a timer that wakes once a minute.
import QtQuick
import MFruit

Column {
    id: face

    // The screen's shorter side, which the size of the time follows.
    property real shortSide: 1080
    // How much of it the time's letters take.
    property real share: 0.12
    // On a picture the date needs as much contrast as the time.
    property color dateColor: Theme.color.secondaryLabel
    property date now: new Date()
    readonly property string dateText: now.toLocaleDateString(Qt.locale(), "dddd d MMMM")
    readonly property string timeText: Qt.formatTime(now, Qt.locale().timeFormat(Locale.ShortFormat).replace(/[:.]ss?/, ""))

    spacing: Theme.space.xxs

    Timer {
        interval: (60 - face.now.getSeconds()) * 1000 - face.now.getMilliseconds() + 50
        running: true
        repeat: true
        onTriggered: face.now = new Date()
    }

    Label {
        objectName: "date"
        anchors.horizontalCenter: parent.horizontalCenter
        textStyle: Theme.type.title3
        color: face.dateColor
        text: face.dateText
    }
    Text {
        objectName: "time"
        anchors.horizontalCenter: parent.horizontalCenter
        font.family: "Inter Display"
        font.pixelSize: Math.round(face.shortSide * face.share)
        font.weight: Font.Bold
        color: Theme.color.label
        text: face.timeText
    }
}
