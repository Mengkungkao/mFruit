// Control Centre on its own surface, on the overlay layer over everything,
// taking the keyboard while it shows: the tiles (ControlCentrePanel) at the
// top right, under the status bar, over the dimmed screen; the bar stays
// as it is, within reach. The status bar's Control Centre button opens and
// closes it, and so does Super+S (labwc asks the shell over D-Bus:
// ShellService); Super+P opens it at the screens. Escape or a tap beside the tiles closes it; Escape closes
// the list of outputs or microphones first, when one is open.
//
// The tiles follow the shell's sources and ask them for changes: Wi-Fi
// (NetworkManager), Bluetooth (BlueZ), Dark Mode (Appearance), Do Not
// Disturb (Notifications), the screen's brightness when it has a backlight
// (Brightness), the volume and mute, the output and the microphone
// (Volume), how several screens work together (Displays), Lock (Locker), Rest,
// and Log Out,
// Restart and Shut Down (SessionControl), which ask first.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

ShellWindow {
    id: root

    // How tall the status bar is: the tiles sit under it.
    property int barHeight: 0
    // When it was asked to open, to log how long it took to show.
    property double askedAt: 0
    // It has opened once: the blur is made then, and kept.
    property bool opened: false

    function open() {
        if (visible)
            return;
        askedAt = Date.now();
        opened = true;
        // A screen with a backlight may have come or gone since.
        Brightness.rescan();
        panel.reset();
        visible = true;
        panel.focusFirst();
    }
    // Super+P: the keyboard at how the screens work together.
    function openAtScreens() {
        open();
        panel.focusScreens();
    }
    function close() {
        confirm.close();
        visible = false;
    }
    function toggle() {
        if (visible)
            close();
        else
            open();
    }
    // Log Out, Restart or Shut Down, once the person says so.
    function ask(action: string) {
        confirm.action = action;
        confirm.title = action === "logOut" ? qsTr("Log out now?")
                        : action === "restart" ? qsTr("Restart now?") : qsTr("Shut down now?");
        confirm.message = action === "logOut" ? qsTr("Apps that are open will close.")
                          : qsTr("Apps that are open will close, and the Raspberry Pi will %1.")
                            .arg(action === "restart" ? qsTr("start again") : qsTr("turn off"));
        confirm.buttons = [{ text: qsTr("Cancel"), role: "cancel" },
                           { text: action === "logOut" ? qsTr("Log Out")
                                   : action === "restart" ? qsTr("Restart") : qsTr("Shut Down"),
                             role: "destructive" }];
        confirm.open();
    }

    scope: "mfruit-shell-control-centre"
    title: "mfruit-shell Control Centre"
    layer: ShellWindow.OverlayLayer
    edges: ShellWindow.TopEdge | ShellWindow.BottomEdge | ShellWindow.LeftEdge | ShellWindow.RightEdge
    exclusiveZone: -1
    keyboard: ShellWindow.ExclusiveKeyboard
    visible: false

    onFrameSwapped: {
        if (askedAt > 0) {
            console.debug(log, "control centre: shown in " + (Date.now() - askedAt) + " ms");
            askedAt = 0;
        }
    }
    onVisibleChanged: console.debug(log, "control centre: " + (visible ? "open" : "closed"))

    LoggingCategory {
        id: log

        name: "mfruit.shell.controlcentre"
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

    // Beside the tiles, under the bar: dimmed, and a tap closes. A
    // MouseArea, not a TapHandler: a handler would see the taps on the tiles
    // too.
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

    // Taps between the tiles stay with the tiles.
    MouseArea {
        x: panel.x
        y: panel.y
        width: panel.width
        height: panel.height
    }

    ControlCentrePanel {
        id: panel

        x: root.width - width - Theme.space.xs
        y: root.barHeight + Theme.space.xs
        width: implicitWidth
        height: implicitHeight
        backdrop: blurred.texture
        origin: Qt.point(x, y)
        maxHeight: root.height - y - Theme.space.xs

        wifiAvailable: Network.available
        wifiEnabled: Network.wifiEnabled
        wifiConnected: Network.kind === "wifi"
        wifiName: Network.name
        bluetoothAvailable: Bluetooth.available
        bluetoothPowered: Bluetooth.powered
        bluetoothConnected: Bluetooth.connected
        dark: Appearance.dark
        doNotDisturb: Notifications.doNotDisturb
        volumeAvailable: Volume.hasOutput
        volume: Volume.volume
        muted: Volume.muted
        soundAvailable: Volume.available
        outputs: Volume.outputs
        inputs: Volume.inputs
        outputName: Volume.outputName
        inputName: Volume.inputName
        arrangements: Displays.arrangements
        brightnessAvailable: Brightness.available
        brightness: Brightness.brightness
        canLock: Locker.available
        canRest: Rest.available
        canLogOut: SessionControl.canLogOut
        canReboot: SessionControl.canReboot
        canPowerOff: SessionControl.canPowerOff

        onWifiRequested: on => Network.setWifiEnabled(on)
        onBluetoothRequested: on => Bluetooth.setPowered(on)
        onDarkRequested: on => Appearance.setDark(on)
        onDoNotDisturbRequested: on => {
            console.debug(log, "control centre: do not disturb " + (on ? "on" : "off"));
            Notifications.doNotDisturb = on;
        }
        onVolumeMoved: volume => Volume.setVolume(volume)
        onBrightnessMoved: brightness => Brightness.setBrightness(brightness)
        onMuteRequested: muted => Volume.setMuted(muted)
        onOutputChosen: device => Volume.chooseOutput(device)
        onInputChosen: device => Volume.chooseInput(device)
        onArrangementChosen: value => {
            // The screens change under it: it makes way for the question.
            root.close();
            Displays.arrange(value);
        }
        onLockRequested: {
            root.close();
            Locker.now();
        }
        onRestRequested: {
            root.close();
            Rest.now();
        }
        onLogOutRequested: root.ask("logOut")
        onRestartRequested: root.ask("restart")
        onShutDownRequested: root.ask("shutDown")

        Keys.onEscapePressed: {
            if (!panel.closeList())
                root.close();
        }
    }

    Alert {
        id: confirm

        property string action: ""

        onClicked: index => {
            if (index !== 1)
                return;
            root.close();
            if (action === "logOut")
                SessionControl.logOut();
            else if (action === "restart")
                SessionControl.reboot();
            else
                SessionControl.powerOff();
        }
        onOpenedChanged: {
            if (!opened && root.visible)
                panel.focusFirst();
        }
    }
}
