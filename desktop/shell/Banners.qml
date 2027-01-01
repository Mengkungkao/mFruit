// Notifications as banners, at the top right of the first screen under the
// status bar, newest on top, at most three (BannerStack): their own surface
// on the overlay layer, over every app. It shows while there are banners or
// one still slides out. It is as wide as a banner and its shadow and as tall
// as the banners, and takes clicks only where they are: the rest goes to the
// apps. It never takes the keyboard.
//
// The server (Notifications) decides how long each one shows, and the
// pointer over them holds them. A tap does the notification's default
// action, or puts the banner away; a swipe to the right or the close button
// puts it away; either way it stays in Notification Centre. While that is
// open, in the same place, no banner shows.
import QtQuick
import MFruit
import MFruit.Shell

ShellWindow {
    id: root

    // Whether there is a screen to show on (Main.qml): with none, the
    // banners wait, and Notification Centre keeps the notifications.
    property bool hasScreen: true
    // Notification Centre is open.
    property bool covered: false
    // How tall the status bar is: the window sits under it.
    property int barHeight: 0
    // Its first frame has gone out since it was shown.
    property bool drawn: false
    // It has shown once: the blur is made then, and kept. A card that goes
    // after the blur it is filled with crashes Qt Quick Shapes.
    property bool used: false
    // Beside and under the banners, for their shadow and the close button.
    readonly property int room: Theme.space.md

    scope: "mfruit-shell-banners"
    title: "mfruit-shell banners"
    layer: ShellWindow.OverlayLayer
    edges: ShellWindow.TopEdge | ShellWindow.RightEdge
    // 0: kept clear of the status bar's zone, so under it.
    exclusiveZone: 0
    keyboard: ShellWindow.NoKeyboard
    width: room + stack.width + Theme.space.sm
    height: Math.max(1, Math.ceil(stack.y + stack.extent + room))
    visible: hasScreen && stack.busy

    onVisibleChanged: {
        if (visible)
            used = true;
        else
            drawn = false;
        console.debug(log, "notifications: banners " + (visible ? "shown" : "gone"));
    }
    onFrameSwapped: {
        if (visible)
            drawn = true;
    }

    LoggingCategory {
        id: log

        name: "mfruit.shell.notifications"
        defaultLogLevel: LoggingCategory.Info
    }

    ShellBackdrop {
        id: blurred

        active: root.used
    }

    // The banners, and a little round them while the pointer is there: the
    // close button sits on a corner.
    InputRegion {
        readonly property int margin: stack.hovered ? Theme.space.xs : 0

        window: root
        active: stack.inputRect.height > 0
        rect: Qt.rect(stack.x - margin, stack.y - margin, stack.inputRect.width + margin,
                      stack.inputRect.height + margin)
    }

    BannerStack {
        id: stack

        x: root.room
        y: Theme.space.xs
        model: Notifications.banners
        cardWidth: Math.min(360, Screen.width - root.room - Theme.space.sm)
        slideDistance: cardWidth + Theme.space.sm + root.room
        covered: root.covered
        ready: root.drawn
        backdrop: blurred.texture
        origin: Qt.point(Screen.width - root.width + x, root.barHeight + y)

        onArrived: (notificationId, summary) => console.debug(log, "notifications: banner for #" + notificationId
                                                              + " \"" + summary + "\"")
        onActivated: (notificationId, hasDefault) => {
            if (hasDefault)
                Notifications.invoke(notificationId, "default");
            else
                Notifications.hideBanner(notificationId);
        }
        onPutAway: notificationId => Notifications.hideBanner(notificationId)
        onActionChosen: (notificationId, key) => Notifications.invoke(notificationId, key)
    }
}
