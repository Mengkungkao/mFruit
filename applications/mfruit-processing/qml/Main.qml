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
    // What is left over the on-screen keyboard on a small screen.
    minimumHeight: 200
    title: "Processing"
    color: Theme.color.groupedBackground

    ProcessingView {
        anchors.fill: parent
        focus: true
        activity: window.activity
    }

    WindowSeen {
        id: eyes

        window: window
    }

    // It looks at the computer only while somebody can see the window: not
    // while the screen is off, or others cover it.
    Binding {
        target: window.activity
        property: "watching"
        value: window.visible && eyes.seen
    }
}
