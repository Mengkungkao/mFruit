// mfruitos-greeter: the login screen, in dark, filling the first screen. cage
// stretches its one window over all screens, side by side, so with several the
// middle of the window is on none of them: the login screen is then put on the
// first that is connected, and the others stay black. It quits once greetd has accepted the session and the login screen has
// faded to black, so greetd can start the session.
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

    // The first screen's place in the window; all of it with a single screen.
    readonly property rect place: {
        // One without a size is connected but shows nothing.
        const shown = Array.from(Application.screens).filter(screen => screen.width > 0 && screen.height > 0);
        if (shown.length < 2)
            return Qt.rect(0, 0, width, height);
        // The window starts at the screens' top left corner, wherever that is.
        const left = Math.min(...shown.map(screen => screen.virtualX));
        const top = Math.min(...shown.map(screen => screen.virtualY));
        return Qt.rect(shown[0].virtualX - left, shown[0].virtualY - top, shown[0].width, shown[0].height);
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
