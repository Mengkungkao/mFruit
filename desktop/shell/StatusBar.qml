// The status bar along the top of one screen, as on a Mac: the app in front
// on the left; buttons for Search, the on-screen keyboard, Wi-Fi,
// Bluetooth, Sound, Battery and Control Centre, and the date and time with
// a dot when notifications have come that nobody has seen, on the right
// (StatusBarContent). It is as tall as suits the screen (sizes.js), keeps
// maximised apps below it (its exclusive zone) and sits on the top layer,
// over them. The values come from the MFruit.Shell singletons, which follow
// D-Bus signals, the sound server's events and the compositor.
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
    height: Sizes.statusBar(Screen.width, Screen.height)

    LoggingCategory {
        id: log

        name: "mfruit.shell.statusbar"
        defaultLogLevel: LoggingCategory.Info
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

        readonly property string entryId: Windows.activeAppId === "" ? "" : Apps.idForAppId(Windows.activeAppId)
        // What shows, and so where each item is.
        readonly property string layoutKey: [width, height, doNotDisturb, keyboardAvailable,
            wifiAvailable || networkKind !== "none", bluetoothAvailable, volumeAvailable, underVoltage, hasBattery].join()

        anchors.fill: parent
        textSize: Sizes.statusText(height)
        glyphSize: Sizes.statusGlyph(height)
        // The app's name from its desktop file, else its app ID; Home when
        // no window has the focus.
        appName: {
            void Apps.revision;
            if (Windows.activeAppId === "")
                return qsTr("Home");
            const name = entryId === "" ? "" : Apps.entry(entryId).name;
            return name ? name : Windows.activeAppId;
        }
        now: root.now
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
        onAppNameChanged: console.debug(log, "status bar: front app " + appName)
        onLayoutKeyChanged: itemsLog.restart()
    }

    // Where each item is, in the screen's coordinates, for the session test,
    // which clicks them.
    Timer {
        id: itemsLog

        interval: 100
        onTriggered: {
            const names = ["searchButton", "keyboardButton", "wifiButton", "bluetoothButton", "soundButton",
                           "batteryButton", "controlCentreButton", "clockButton"];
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
            console.debug(log, "status bar: items " + found.join(" ") + " height " + root.height);
        }
    }

    Component.onCompleted: {
        console.info("mfruit-shell: status bar on " + Screen.name);
        itemsLog.restart();
    }
}
