// The Settings window. mfruit-settings (src/main.cpp) loads it, with the page
// to open first from its command line, and shows it at a size for the screen
// (src/settingswindow.h).
import QtQuick
import MFruit

Window {
    id: window

    property string startPath: ""

    // Settings was started again, with a page.
    function openPage(path: string): void {
        view.navigator.openPath(path);
    }

    minimumWidth: 360
    minimumHeight: 420
    title: view.title
    color: Theme.color.groupedBackground

    SettingsView {
        id: view

        anchors.fill: parent
        focus: true
        startPath: window.startPath
    }
}
