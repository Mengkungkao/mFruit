// The time and the date in large letters, on the login screen and the lock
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
    property date now: new Date()

    spacing: Theme.space.xxs

    Timer {
        interval: (60 - face.now.getSeconds()) * 1000 - face.now.getMilliseconds() + 50
        running: true
        repeat: true
        onTriggered: face.now = new Date()
    }

    Text {
        objectName: "time"
        anchors.horizontalCenter: parent.horizontalCenter
        font.family: "Inter Display"
        font.pixelSize: Math.round(face.shortSide * 0.12)
        font.weight: Font.Bold
        color: Theme.color.label
        text: Qt.formatTime(face.now, Qt.locale().timeFormat(Locale.ShortFormat).replace(/[:.]ss?/, ""))
    }
    Label {
        objectName: "date"
        anchors.horizontalCenter: parent.horizontalCenter
        textStyle: Theme.type.title3
        color: Theme.color.secondaryLabel
        text: face.now.toLocaleDateString(Qt.locale(), "dddd d MMMM")
    }
}
