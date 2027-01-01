// The app's window. MFruit has mFruit OS's own colours, text and controls; they
// follow dark mode by themselves.
import QtQuick
import MFruit

Window {
    id: window

    // From main.py.
    required property var counter

    width: 420
    height: 360
    minimumWidth: 300
    minimumHeight: 260
    visible: true
    color: Theme.color.groupedBackground

    Column {
        anchors.centerIn: parent
        width: Math.min(parent.width - 2 * Theme.space.margin, 380)
        spacing: Theme.space.lg

        Label {
            objectName: "count"
            anchors.horizontalCenter: parent.horizontalCenter
            textStyle: Theme.type.largeTitle
            text: window.counter.count
        }

        GroupedList {
            width: parent.width
            footer: "The number is kept when the app is closed."

            ListRow {
                objectName: "add"
                text: "Add one"
                onClicked: window.counter.add()
            }
        }
    }
}
