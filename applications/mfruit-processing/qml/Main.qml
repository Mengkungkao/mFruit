// Processing's window. mfruit-processing (src/main.cpp) loads it, with its
// Activity.
import QtQuick
import MFruit

Window {
    id: window

    required property Activity activity

    width: 1000
    height: 720
    minimumWidth: 360
    minimumHeight: 420
    title: "Processing"
    color: Theme.color.groupedBackground

    ProcessingView {
        anchors.fill: parent
        focus: true
        activity: window.activity
    }

    // It looks at the computer only while there is a window.
    Binding {
        target: window.activity
        property: "watching"
        value: window.visible
    }
}
