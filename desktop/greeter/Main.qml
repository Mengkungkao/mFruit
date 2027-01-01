// mfruitos-greeter: the login screen, in dark, filling the first screen. cage
// stretches its one window over all screens, side by side, so with several the
// middle of the window is on none of them: the login screen is then put on the
// first that is connected, and the others stay black. It quits once greetd has
// accepted the session and the login screen has faded to black, so greetd can
// start the session.
import QtQuick
import MFruit
import MFruit.Greeter

Window {
    id: window

    width: 1280
    height: 800
    visible: true
    title: "mFruit OS"
    color: "black"

    Component.onCompleted: Theme.colorScheme = Qt.ColorScheme.Dark

    // An HDMI port that cmdline.txt forces on (video=HDMI-A-1:...D) counts as
    // connected with nothing plugged in. A monitor says what it is; such a port
    // does not. A built-in panel never does, and is always there.
    function answers(screen: var): bool {
        return !screen.name.startsWith("HDMI-") || !["", "Unknown"].includes(screen.model);
    }

    // The first screen's place in the window; all of it with a single screen.
    readonly property rect place: {
        // One without a size is connected but shows nothing.
        const shown = Array.from(Application.screens).filter(screen => screen.width > 0 && screen.height > 0);
        if (shown.length < 2)
            return Qt.rect(0, 0, width, height);
        // The window starts at the screens' top left corner, wherever that is.
        const left = Math.min(...shown.map(screen => screen.virtualX));
        const top = Math.min(...shown.map(screen => screen.virtualY));
        const first = shown.find(answers) ?? shown[0];
        return Qt.rect(first.virtualX - left, first.virtualY - top, first.width, first.height);
    }

    // Touch belongs to the built-in panel, which mfruitos-greeter turns as
    // cmdline.txt says: cage leaves both to us.
    PanelTouch {
        target: window
        turns: {
            const at = Application.arguments.indexOf("--panel-turns");
            return at < 0 ? 0 : parseInt(Application.arguments[at + 1]) || 0;
        }
        place: {
            const shown = Array.from(Application.screens).filter(screen => screen.width > 0 && screen.height > 0);
            const panel = shown.find(screen => /^(DSI|eDP|LVDS)-/.test(screen.name));
            if (!panel)
                return Qt.rect(0, 0, 0, 0);
            const left = Math.min(...shown.map(screen => screen.virtualX));
            const top = Math.min(...shown.map(screen => screen.virtualY));
            return Qt.rect(panel.virtualX - left, panel.virtualY - top, panel.width, panel.height);
        }
    }

    LoginScreen {
        x: window.place.x
        y: window.place.y
        width: window.place.width
        height: window.place.height
        focus: true
        onDone: Qt.quit()
    }
}
