// What someone at the HAT sees while measure.py counts the touch reports: it
// says what to do, and keeps the finger from moving things on the desktop.
//
// qml6 Touch.qml -- <output>
import QtQuick
import QtQuick.Window

Window {
    id: window

    readonly property string output: Qt.application.arguments[Qt.application.arguments.length - 1]

    color: finger.pressed ? "#1f7a3d" : "#1b4f9c"
    title: "Whisplay touch"

    Component.onCompleted: {
        const found = Qt.application.screens.filter(screen => screen.name === window.output);
        if (found.length > 0)
            window.screen = found[0];
        window.showFullScreen();
    }

    Text {
        anchors.centerIn: parent
        width: parent.width * 0.85
        text: finger.pressed ? "Keep moving in circles" : "Put one finger here and move it in circles"
        color: "white"
        font.pixelSize: 40
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
    }

    MouseArea {
        id: finger
        anchors.fill: parent
    }
}
