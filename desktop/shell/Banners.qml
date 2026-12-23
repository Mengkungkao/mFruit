// Notifications as banners, at the top of the first screen under the status
// bar, newest on top, at most three: their own surface on the overlay layer,
// over every app, as tall as the banners and no wider than one, so it takes
// no taps meant for the apps beside it. It shows while there are banners.
// It never takes the keyboard.
//
// The server (Notifications) decides how long each one shows. A tap does
// the notification's default action, or puts the banner away; a swipe up
// puts it away; either way it stays in Notification Centre.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

ShellWindow {
    id: root

    readonly property int most: 3
    // Whether there is a screen to show on (Main.qml): with none, the
    // banners wait, and Notification Centre keeps the notifications.
    property bool hasScreen: true

    scope: "mfruit-shell-banners"
    title: "mfruit-shell banners"
    layer: ShellWindow.OverlayLayer
    edges: ShellWindow.TopEdge
    // 0: kept clear of the status bar's zone, so under it.
    exclusiveZone: 0
    keyboard: ShellWindow.NoKeyboard
    width: Math.min(420, Screen.width - 2 * Theme.space.md)
    height: Math.max(1, stack.height + 2 * Theme.space.xs)
    visible: hasScreen && list.count > 0

    onVisibleChanged: console.debug(log, "notifications: banners " + (visible ? "shown" : "gone"))

    LoggingCategory {
        id: log

        name: "mfruit.shell.notifications"
        defaultLogLevel: LoggingCategory.Info
    }

    ShellBackdrop {
        id: blurred

        active: root.visible
    }

    Column {
        id: stack

        y: Theme.space.xs
        width: parent.width
        spacing: Theme.space.xs

        Repeater {
            id: list

            model: Notifications.banners

            delegate: BannerCard {
                id: banner

                // The roles that are BannerCard's own properties, then the rest.
                required appName
                required summary
                required body
                required image
                required iconName
                required actions
                required property int index
                required property int notificationId
                required property bool hasDefault
                required property int urgency

                width: stack.width
                visible: index < root.most
                height: visible ? implicitHeight : 0
                critical: urgency >= 2
                backdrop: blurred.texture
                backdropOffset: Qt.point((Screen.width - root.width) / 2, y + stack.y)

                onClicked: {
                    if (hasDefault)
                        Notifications.invoke(notificationId, "default");
                    else
                        Notifications.hideBanner(notificationId);
                }
                onDismissed: Notifications.hideBanner(notificationId)
                onActionChosen: key => Notifications.invoke(notificationId, key)

                Component.onCompleted: console.debug(log, "notifications: banner for #" + notificationId + " \""
                                                     + summary + "\"")
            }
        }
    }
}
