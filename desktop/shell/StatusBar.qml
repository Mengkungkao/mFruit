// The status bar along the top of one screen, as on a Mac: the app in front
// on that screen on the left, with its window's buttons while the window is
// in full screen; buttons for Search, the on-screen keyboard, Wi-Fi,
// Bluetooth, Sound, Battery and Control Centre, and the date and time with
// a dot when notifications have come that nobody has seen, on the right
// (StatusBarContent). It is as tall as suits the screen (sizes.js), keeps
// maximised apps below it (its exclusive zone) and sits on the top layer,
// over them. It fades in with the rest of the desktop when the shell starts
// (Entrance), but keeps its room from the first. The values come from the
// MFruit.Shell singletons, which follow D-Bus signals, the sound server's
// events and the compositor.
//
// Wi-Fi, Bluetooth, Sound and Battery ask for their menu (Main.qml opens it
// under them); the clock asks for Notification Centre, the switches for
// Control Centre.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell
import "sizes.js" as Sizes

ShellWindow {
    id: root

    required property date now
    required property string timeFormat
    // The screen it was made for. Screen.name is another's while two screens
    // show the same: the window is on both.
    required property string screenName
    // How the bar comes in, and whether its first frame is on the screen.
    required property Entrance entrance
    readonly property alias drawn: firstFrame.done
    // The wallpaper behind it has its picture.
    readonly property alias loaded: blurred.settled
    // What is open from this bar (StatusBarContent.openItem).
    property string openItem: ""
    readonly property alias content: content

    signal notificationsRequested
    signal controlCentreRequested
    signal searchRequested
    signal keyboardRequested
    signal menuRequested(string kind, rect anchor)

    scope: "mfruit-shell-status-bar"
    title: "mfruit-shell status bar"
    layer: ShellWindow.TopLayer
    edges: ShellWindow.TopEdge | ShellWindow.LeftEdge | ShellWindow.RightEdge
    exclusiveZone: height
    width: Screen.width
    height: Sizes.statusBar(Screen.width, Screen.height, content.touchTargets)

    LoggingCategory {
        id: log

        name: "mfruit.shell.statusbar"
        defaultLogLevel: LoggingCategory.Info
    }

    FirstFrame {
        id: firstFrame

        window: root
    }

    // The wallpaper, blurred once, under the material.
    ShellBackdrop {
        id: blurred
    }

    MaterialRect {
        anchors.fill: parent
        radius: 0
        material: Theme.material.thin
        backdrop: blurred.texture
    }

    StatusBarContent {
        id: content

        // The window in front on this screen, not on another.
        readonly property var front: {
            void Windows.revision;
            return Windows.front(root.Screen.name);
        }
        readonly property string frontAppId: front.appId ?? ""
        readonly property string entryId: frontAppId === "" ? "" : Apps.idForAppId(frontAppId)

        anchors.fill: parent
        // On a screen for fingers the bar is taller, and what it shows stays
        // as it is, so that everything still fits.
        textSize: Sizes.statusText(Sizes.statusBar(root.Screen.width, root.Screen.height))
        glyphSize: Sizes.statusGlyph(Sizes.statusBar(root.Screen.width, root.Screen.height))
        // The app's name from its desktop file, else its app ID; Home when
        // no window shows here.
        appName: {
            void Apps.revision;
            if (front.id === undefined)
                return qsTr("Home");
            const name = entryId === "" ? "" : Apps.entry(entryId).name;
            return name ? name : frontAppId;
        }
        // A window that covers this bar too (a video) has none.
        windowButtons: front.maximized === true && front.fullscreen !== true
        touchTargets: Windows.isBuiltIn(root.screenName)
        now: root.now
        timeFormat: root.timeFormat
        unreadNotifications: Notifications.unread
        doNotDisturb: Notifications.doNotDisturb
        wifiAvailable: Network.available
        wifiEnabled: Network.wifiEnabled
        networkKind: Network.kind
        wifiName: Network.name
        wifiStrength: Network.strength
        bluetoothAvailable: Bluetooth.available
        bluetoothPowered: Bluetooth.powered
        bluetoothConnected: Bluetooth.connected
        volumeAvailable: Volume.available
        volume: Volume.volume
        muted: Volume.muted
        underVoltage: Power.underVoltage
        hasBattery: Power.hasBattery
        batteryPercentage: Power.percentage
        batteryLow: Power.batteryLow
        charging: Power.charging
        keyboardAvailable: Keyboard.available
        keyboardVisible: Keyboard.visible
        openItem: root.openItem

        onMenuRequested: (kind, anchor) => root.menuRequested(kind, anchor)
        onSearchRequested: root.searchRequested()
        onKeyboardRequested: root.keyboardRequested()
        onControlCentreRequested: root.controlCentreRequested()
        onNotificationsRequested: root.notificationsRequested()
        onCloseRequested: Windows.closeWindow(front.id)
        onMinimizeRequested: Windows.minimizeWindow(front.id)
        onRestoreRequested: Windows.setFullScreen(front.id, false)
        onAppNameChanged: root.logFrontApp()
        onClockTextChanged: root.logClock()
        onLaidOut: root.logItems()
    }

    // The black it comes out of (Entrance).
    Rectangle {
        anchors.fill: parent
        color: "black"
        opacity: root.entrance.cover
        visible: opacity > 0
    }

    // The bar is made before its logging category has its name: what
    // changes meanwhile is said once it has.
    property bool canLog: false

    function logFrontApp() {
        if (canLog)
            console.debug(log, "status bar: front app " + content.appName);
    }

    function logClock() {
        if (canLog)
            console.debug(log, "status bar: clock " + content.clockText);
    }

    // Where each item is, in the screen's coordinates, for the session test,
    // which clicks them: said when the icons have been laid out, and only
    // when that changed something.
    property string itemsLine: ""

    function logItems() {
        if (!canLog)
            return;
        const names = ["searchButton", "wifiButton", "bluetoothButton", "soundButton",
                       "batteryButton", "controlCentreButton", "clockButton", "keyboardButton",
                       "windowCloseButton", "windowMinimizeButton", "windowRestoreButton"];
        const found = [];
        const visit = item => {
            if (names.indexOf(item.objectName) >= 0 && item.visible) {
                const corner = item.mapToItem(content, 0, 0);
                found.push(item.objectName + " " + Math.round(corner.x) + " " + Math.round(item.width));
            }
            for (let i = 0; i < item.children.length; ++i)
                visit(item.children[i]);
        };
        visit(content);
        const line = found.join(" ") + " height " + root.height;
        if (line === itemsLine)
            return;
        itemsLine = line;
        console.debug(log, "status bar: items " + line);
    }

    Component.onCompleted: {
        console.info("mfruit-shell: status bar on " + Screen.name);
        canLog = true;
        logFrontApp();
        logClock();
        logItems();
    }
}
