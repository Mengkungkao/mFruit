// Search for apps on its own surface, on the overlay layer over everything,
// taking the keyboard while it shows. Super opens and closes it (labwc asks
// the shell over D-Bus: ShellService), and so does the home screen's Search
// pill. Starting an app closes it.
import QtQuick
import MFruit

ShellWindow {
    id: root

    // When it was asked to open, to log how long it took to show.
    property double askedAt: 0

    function open() {
        if (visible)
            return;
        askedAt = Date.now();
        panel.reset();
        visible = true;
    }
    function close() {
        visible = false;
    }
    function toggle() {
        if (visible)
            close();
        else
            open();
    }

    scope: "mfruit-shell-search"
    title: "mfruit-shell search"
    layer: ShellWindow.OverlayLayer
    edges: ShellWindow.TopEdge | ShellWindow.BottomEdge | ShellWindow.LeftEdge | ShellWindow.RightEdge
    exclusiveZone: -1
    keyboard: ShellWindow.ExclusiveKeyboard
    visible: false

    onFrameSwapped: {
        if (askedAt > 0) {
            console.debug(log, "search: shown in " + (Date.now() - askedAt) + " ms");
            askedAt = 0;
        }
    }
    onVisibleChanged: console.debug(log, "search: " + (visible ? "open" : "closed"))

    LoggingCategory {
        id: log

        name: "mfruit.shell.search"
        defaultLogLevel: LoggingCategory.Info
    }

    SearchPanel {
        id: panel

        anchors.fill: parent
        onCloseRequested: root.close()
        onLaunched: root.close()
    }
}
