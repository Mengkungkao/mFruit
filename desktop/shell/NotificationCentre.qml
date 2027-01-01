// Notification Centre on its own surface, on the overlay layer over
// everything, taking the keyboard while it is open: the notifications that
// came (NotificationList) on a panel at the right edge, under the status
// bar, as tall as the screen allows. It slides in from beyond the edge and
// out the same way; the screen beside it stays as it is, and the bar within
// reach. A click on the status bar's date and time opens and closes it, and
// so does Super+N (labwc asks the shell over D-Bus: ShellService). Escape or
// a click beside the panel closes it. Opening it marks every notification
// seen.
//
// From the moment it closes, keys and clicks go to what is under it, and
// showing is false; the surface is there until the panel has slid out.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

ShellWindow {
    id: root

    // How tall the status bar is: the panel sits under it.
    property int barHeight: 0
    required property date now
    required property string timeFormat
    property double askedAt: 0
    // It has opened once: the blur is made then, and kept.
    property bool opened: false
    // It is open: not when it slides out.
    property bool showing: false
    // Its first frame has gone out since it was shown: the slide would be
    // over before it is seen.
    property bool drawn: false
    // The panel slides where it goes: on before drawn, which sends it in.
    property bool slides: false

    function open() {
        if (showing)
            return;
        if (!visible) {
            askedAt = Date.now();
            notifications.collapse();
        }
        opened = true;
        showing = true;
        visible = true;
        keys.forceActiveFocus();
        Notifications.markRead();
    }
    function close() {
        if (!showing)
            return;
        showing = false;
        // What came while it was open was seen too.
        Notifications.markRead();
        sheet.hideIfAway();
    }
    // Without the slide: something else opens in its place, or its screen
    // has gone.
    function closeNow() {
        close();
        visible = false;
    }
    function toggle() {
        if (showing)
            close();
        else
            open();
    }

    scope: "mfruit-shell-notification-centre"
    title: "mfruit-shell Notification Centre"
    layer: ShellWindow.OverlayLayer
    edges: ShellWindow.TopEdge | ShellWindow.BottomEdge | ShellWindow.LeftEdge | ShellWindow.RightEdge
    exclusiveZone: -1
    keyboard: showing ? ShellWindow.ExclusiveKeyboard : ShellWindow.NoKeyboard
    visible: false

    onFrameSwapped: {
        if (visible && !drawn) {
            slides = true;
            drawn = true;
        }
        if (askedAt > 0) {
            console.debug(log, "notifications: centre shown in " + (Date.now() - askedAt) + " ms");
            askedAt = 0;
        }
    }
    onVisibleChanged: {
        if (!visible) {
            slides = false;
            drawn = false;
        }
    }
    onShowingChanged: console.debug(log, "notifications: centre " + (showing ? "open with " + Notifications.count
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
        active: root.showing
        rect: Qt.rect(0, root.barHeight, root.width, Math.max(0, root.height - root.barHeight))
    }

    // Beside the panel, under the bar: a click closes.
    MouseArea {
        y: root.barHeight
        width: parent.width
        height: parent.height - y
        onClicked: root.close()
    }

    Item {
        id: keys

        focus: true
        Keys.onEscapePressed: root.close()
    }

    MaterialRect {
        id: sheet

        readonly property bool out: !root.showing || !root.drawn
        readonly property real inPlace: root.width - width - Theme.space.xs
        readonly property bool away: out && (Theme.reduceMotion ? opacity === 0 : x >= root.width - 1)

        function hideIfAway() {
            if (!root.showing && away)
                root.visible = false;
        }

        // With Reduce Motion it fades, in place.
        x: out && !Theme.reduceMotion ? root.width : inPlace
        y: root.barHeight + Theme.space.xs
        width: Math.min(380, root.width - 2 * Theme.space.xs)
        height: root.height - y - Theme.space.xs
        opacity: out && Theme.reduceMotion ? 0 : 1
        radius: Theme.radius.panel
        material: Theme.material.regular
        backdrop: blurred.texture
        backdropOffset: Qt.point(x, y)

        onAwayChanged: hideIfAway()

        // Only once it is on the screen: a window that gets its size does not
        // slide.
        Behavior on x {
            enabled: root.slides
            Spring {
                preset: Theme.motion.smooth
            }
        }
        Behavior on opacity {
            NumberAnimation {
                duration: Theme.motion.fade
            }
        }

        // Clicks on the panel stay on the panel.
        MouseArea {
            anchors.fill: parent
        }

        NotificationList {
            id: notifications

            anchors.fill: parent
            model: Notifications
            doNotDisturb: Notifications.doNotDisturb
            now: root.now
            timeFormat: root.timeFormat
            backdrop: blurred.texture
            origin: Qt.point(sheet.x, sheet.y)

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
