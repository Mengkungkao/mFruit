// The app switcher (Alt+Tab) on its own surface, on the overlay layer over
// everything, taking the keyboard while it shows. labwc's Alt+Tab and
// Alt+Shift+Tab ask the shell over D-Bus (ShellService.NextWindow and
// PreviousWindow): the first opens it on the window used before the active
// one, the next ones move along. Letting go of Alt brings the chosen window
// forward.
//
// labwc keeps Alt+Tab for itself, so the shell sees the Tab presses only as
// those calls, and sees Alt let go once its surface has the keyboard. Alt
// may be let go before that, in a quick Alt+Tab: when the surface gets the
// keyboard with Alt already up, the switch happens at once. Should the
// keyboard never come, it happens after a moment all the same.
//
// Super+Tab (ShellService.ToggleSwitcher) opens it with no Alt to hold, as
// for a mouse or a touch screen: it stays until a window is chosen (a tap,
// Return) or it is put away (Escape, a tap beside the cards, Super+Tab).
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

ShellWindow {
    id: root

    // When it was asked to open, to log how long it took to show.
    property double askedAt: 0
    // Opened with Super+Tab: it stays open without Alt.
    property bool staying: false

    // Alt+Tab (1) or Alt+Shift+Tab (-1).
    function step(by: int) {
        if (visible) {
            // labwc asks again for each repeat of a held Tab.
            panel.turn(by, Date.now());
            return;
        }
        start(by, false);
    }
    // Super+Tab.
    function open() {
        start(1, true);
    }
    function start(by: int, stays: bool) {
        const windows = Windows.recent();
        if (windows.length === 0) {
            console.debug(log, "switcher: no windows");
            return;
        }
        panel.windows = windows;
        // The active window is first: start on the one before it, or on the
        // last one going backwards. With none active (all minimised, say),
        // start on the first.
        if (windows.length === 1 || (by > 0 && !windows[0].activated))
            panel.current = 0;
        else
            panel.current = by > 0 ? 1 : windows.length - 1;
        staying = stays;
        panel.choosesOnAltRelease = !stays;
        panel.shown = stays;
        askedAt = Date.now();
        visible = true;
        panel.forceActiveFocus();
        if (!stays) {
            reveal.restart();
            fallback.restart();
        }
        console.debug(log, "switcher: open with " + windows.length + " window(s): "
                      + windows.map(w => w.appId + " \"" + w.title + "\"").join(", ")
                      + (stays ? " (until one is chosen)" : ""));
    }
    function close() {
        visible = false;
        reveal.stop();
        fallback.stop();
    }
    function choose(windowId: int) {
        const window = panel.windows.find(w => w.id === windowId);
        close();
        if (!window)
            return;
        console.debug(log, "switcher: chose " + window.appId + " \"" + window.title + "\"");
        Windows.activateWindow(windowId);
    }
    // The list again, after a window opened, closed or changed, with the
    // same window chosen if it is still there.
    function refresh() {
        const chosenId = panel.count > 0 ? panel.windows[panel.current].id : 0;
        const windows = Windows.recent();
        if (windows.length === 0) {
            close();
            return;
        }
        panel.windows = windows;
        const at = windows.findIndex(w => w.id === chosenId);
        panel.current = at >= 0 ? at : Math.min(panel.current, windows.length - 1);
    }

    scope: "mfruit-shell-switcher"
    title: "mfruit-shell app switcher"
    layer: ShellWindow.OverlayLayer
    edges: ShellWindow.TopEdge | ShellWindow.BottomEdge | ShellWindow.LeftEdge | ShellWindow.RightEdge
    exclusiveZone: -1
    keyboard: ShellWindow.ExclusiveKeyboard
    visible: false

    onActiveChanged: {
        if (!active || !visible || staying)
            return;
        fallback.stop();
        if (!ShellService.altHeld()) {
            console.debug(log, "switcher: Alt was already let go");
            panel.choose();
        }
    }
    onFrameSwapped: {
        if (askedAt > 0) {
            console.debug(log, "switcher: shown in " + (Date.now() - askedAt) + " ms");
            askedAt = 0;
        }
    }
    onVisibleChanged: {
        if (!visible)
            console.debug(log, "switcher: closed");
    }

    LoggingCategory {
        id: log

        name: "mfruit.shell.switcher"
        defaultLogLevel: LoggingCategory.Info
    }

    // The cards fade in only if Alt is still held after a moment.
    Timer {
        id: reveal

        interval: 120
        onTriggered: panel.shown = true
    }
    Timer {
        id: fallback

        interval: 1500
        onTriggered: {
            console.debug(log, "switcher: the keyboard did not come");
            panel.choose();
        }
    }

    Connections {
        target: Windows

        function onWindowsChanged() {
            if (root.visible)
                root.refresh();
        }
    }

    SwitcherPanel {
        id: panel

        anchors.fill: parent
        onChosen: windowId => root.choose(windowId)
        onCancelled: {
            console.debug(log, "switcher: cancelled");
            root.close();
        }
        onCloseRequested: windowId => {
            const window = windows.find(w => w.id === windowId);
            console.debug(log, "switcher: closing " + (window ? window.appId + " \"" + window.title + "\"" : windowId));
            Windows.closeWindow(windowId);
        }
    }
}
