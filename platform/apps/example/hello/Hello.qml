import QtCore
import QtQuick
import QtQuick.Window

Window {
    id: window

    // After "--": the version and the folder for the app's data.
    readonly property list<string> given: Qt.application.arguments.slice(-2)

    title: "Hello"
    width: 480
    height: 320
    visible: true
    color: "#f2f2f7"

    Settings {
        id: kept

        property int opened: 0

        location: "file://" + window.given[1] + "/hello.ini"
        Component.onCompleted: opened = opened + 1
    }

    Column {
        anchors.centerIn: parent
        spacing: 12

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "Hello from version " + window.given[0]
            font.pixelSize: 28
            color: "#1c1c1e"
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: kept.opened === 1 ? "Opened once" : "Opened " + kept.opened + " times"
            font.pixelSize: 17
            color: "#6c6c70"
        }
    }
}
