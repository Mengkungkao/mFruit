// A status bar menu on its own surface, on the overlay layer over
// everything, taking the keyboard while it shows: the card
// (StatusMenuPanel) under the icon that opened it. The surface covers the
// screen, so a click beside the card closes it (the click goes no further),
// but it takes no input over the status bar: there a click or the pointer
// reaches the bar, which opens another menu, or closes this one when it is
// its own. Escape closes it too. One for each screen, under that screen's
// bar.
//
// The menus follow the shell's sources and ask them for changes: Wi-Fi
// (NetworkManager), Bluetooth (BlueZ), the volume, mute, the output and the
// microphone (the sound server). Battery only shows the charge (UPower).
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell
import "sizes.js" as Sizes

ShellWindow {
    id: root

    // How tall this screen's status bar is: the menu sits under it.
    property int barHeight: 0
    readonly property alias kind: panel.kind
    // It has opened once: the blur is made then, and kept.
    property bool opened: false

    // Opens the menu for `kind` under `anchor`, the icon. From another menu
    // it switches at once, as along a Mac's menu bar; from nothing it fades
    // in.
    function open(kind: string, anchor: rect) {
        const switching = visible;
        panel.kind = kind;
        panel.anchor = anchor;
        opened = true;
        visible = true;
        if (!switching)
            panel.appear();
        panel.focusFirst();
        console.debug(log, "status menu: " + kind + " open");
    }
    function close() {
        if (!visible)
            return;
        visible = false;
        console.debug(log, "status menu: closed");
    }

    scope: "mfruit-shell-menu"
    title: "mfruit-shell menu"
    layer: ShellWindow.OverlayLayer
    edges: ShellWindow.TopEdge | ShellWindow.BottomEdge | ShellWindow.LeftEdge | ShellWindow.RightEdge
    exclusiveZone: -1
    keyboard: ShellWindow.ExclusiveKeyboard
    visible: false

    LoggingCategory {
        id: log

        name: "mfruit.shell.statusmenu"
        defaultLogLevel: LoggingCategory.Info
    }

    ShellBackdrop {
        id: blurred

        active: root.opened
    }

    // Not over the bar: the bar takes its own clicks.
    InputRegion {
        window: root
        rect: Qt.rect(0, root.barHeight, root.width, Math.max(0, root.height - root.barHeight))
    }

    // Beside the card: a click closes it. A MouseArea, not a TapHandler: a
    // handler would see the clicks on the card too.
    MouseArea {
        anchors.fill: parent
        onClicked: root.close()
    }

    StatusMenuPanel {
        id: panel

        anchors.fill: parent
        screenWidth: root.width
        barHeight: root.barHeight
        textSize: Sizes.statusText(Sizes.statusBar(root.Screen.width, root.Screen.height))
        backdrop: blurred.texture

        wifiAvailable: Network.available
        wifiEnabled: Network.wifiEnabled
        networkKind: Network.kind
        wifiName: Network.name
        wifiStrength: Network.strength
        bluetoothAvailable: Bluetooth.available
        bluetoothPowered: Bluetooth.powered
        bluetoothNames: Bluetooth.connectedNames
        volumeAvailable: Volume.hasOutput
        volume: Volume.volume
        muted: Volume.muted
        outputs: Volume.outputs
        inputs: Volume.inputs
        hasBattery: Power.hasBattery
        batteryPercentage: Power.percentage
        batteryLow: Power.batteryLow
        charging: Power.charging

        onWifiRequested: on => {
            console.debug(log, "status menu: wifi " + (on ? "on" : "off"));
            Network.setWifiEnabled(on);
        }
        onBluetoothRequested: on => {
            console.debug(log, "status menu: bluetooth " + (on ? "on" : "off"));
            Bluetooth.setPowered(on);
        }
        onVolumeMoved: volume => Volume.setVolume(volume)
        onMuteRequested: muted => Volume.setMuted(muted)
        onOutputChosen: device => Volume.chooseOutput(device)
        onInputChosen: device => Volume.chooseInput(device)

        Keys.onEscapePressed: root.close()
    }
}
