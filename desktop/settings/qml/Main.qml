// The Settings window. mfruit-settings (src/main.cpp) loads it, with the page
// to open first from its command line.
import QtQuick
import MFruit

Window {
    id: window

    property string startPath: ""

    width: 760
    height: 640
    minimumWidth: 360
    minimumHeight: 420
    visible: true
    title: view.title
    color: Theme.color.groupedBackground

    SettingsView {
        id: view

        anchors.fill: parent
        focus: true
        startPath: window.startPath
    }
}
