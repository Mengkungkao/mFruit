// Notification Centre on its own surface, on the overlay layer over
// everything, taking the keyboard while it shows: the notifications that
// came (NotificationList) at the top left, under the status bar, over the
// dimmed screen; the bar stays as it is, within reach. A click on the
// status bar's date and time opens and closes it, and so does Super+N (labwc asks the shell over D-Bus:
// ShellService). Escape or a tap beside the list closes it. Opening it
// marks every notification seen.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

ShellWindow {
    id: root

    // How tall the status bar is: the list sits under it.
    property int barHeight: 0
    required property date now
    required property string timeFormat
    property double askedAt: 0
    property bool opened: false

    function open() {
        if (visible)
            return;
        askedAt = Date.now();
        opened = true;
        visible = true;
        keys.forceActiveFocus();
        Notifications.markRead();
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

    scope: "mfruit-shell-notification-centre"
    title: "mfruit-shell Notification Centre"
    layer: ShellWindow.OverlayLayer
    edges: ShellWindow.TopEdge | ShellWindow.BottomEdge | ShellWindow.LeftEdge | ShellWindow.RightEdge
    exclusiveZone: -1
    keyboard: ShellWindow.ExclusiveKeyboard
    visible: false

    onFrameSwapped: {
        if (askedAt > 0) {
            console.debug(log, "notifications: centre shown in " + (Date.now() - askedAt) + " ms");
            askedAt = 0;
        }
    }
    onVisibleChanged: console.debug(log, "notifications: centre " + (visible ? "open with " + Notifications.count
                                                                                + " notification(s)" : "closed"))

    LoggingCategory {
        id: log

        name: "mfruit.shell.notifications"
        defaultLogLevel: LoggingCategory.Info
    }

    ShellBackdrop {
        id: blurred

        active: root.opened
    }

    // Not over the status bar: the bar stays as it is and takes its own
    // clicks, so its buttons open another panel or a menu, or close this.
    InputRegion {
        window: root
        rect: Qt.rect(0, root.barHeight, root.width, Math.max(0, root.height - root.barHeight))
    }

    // Beside the list, under the bar: dimmed, and a tap closes.
    Rectangle {
        y: root.barHeight
        width: parent.width
        height: parent.height - y
        color: Theme.color.scrim
        opacity: 0.4

        MouseArea {
            anchors.fill: parent
            onClicked: root.close()
        }
    }

    Item {
        id: keys

        focus: true
        Keys.onEscapePressed: root.close()
    }

    MaterialRect {
        id: sheet

        x: Theme.space.xs
        y: root.barHeight + Theme.space.xs
        width: Math.min(420, root.width - 2 * Theme.space.xs)
        height: Math.min(root.height - y - Theme.space.xs, notifications.implicitHeight + 2 * Theme.space.md)
        radius: Theme.radius.panel
        material: Theme.material.thin
        backdrop: blurred.texture
        backdropOffset: Qt.point(x, y)

        // Taps on the sheet stay on the sheet.
        MouseArea {
            anchors.fill: parent
        }

        NotificationList {
            id: notifications

            x: Theme.space.md
            y: Theme.space.md
            width: parent.width - 2 * Theme.space.md
            height: parent.height - 2 * Theme.space.md
            model: Notifications
            doNotDisturb: Notifications.doNotDisturb
            now: root.now
            timeFormat: root.timeFormat
            backdrop: blurred.texture
            origin: Qt.point(sheet.x + x, sheet.y + y)

            onActivated: (notificationId, hasDefault) => {
                if (!hasDefault)
                    return;
                Notifications.invoke(notificationId, "default");
                root.close();
            }
            onDismissRequested: notificationId => Notifications.dismiss(notificationId)
            onActionChosen: (notificationId, key) => {
                Notifications.invoke(notificationId, key);
                root.close();
            }
            onClearRequested: Notifications.clear()
        }
    }
}
