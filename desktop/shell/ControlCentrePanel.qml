// Control Centre's tiles: Wi-Fi, Bluetooth, Dark Mode and Do Not Disturb,
// the volume with a mute button, and Log Out, Restart and Shut Down. It
// shows the values it is given and asks for changes through its signals;
// ControlCentre.qml connects them to the shell's sources, the tests to
// their own.
//
// Tab goes through the tiles in reading order, Space flips a switch, the
// arrow keys move the volume, and Space or Enter press a power button.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Item {
    id: panel

    property bool wifiAvailable: true
    property bool wifiEnabled: false
    // Connected to a Wi-Fi network, and its name.
    property bool wifiConnected: false
    property string wifiName: ""
    property bool bluetoothAvailable: true
    property bool bluetoothPowered: false
    property int bluetoothConnected: 0
    property bool dark: false
    property bool doNotDisturb: false
    property bool volumeAvailable: true
    property real volume: 0
    property bool muted: false
    property bool canLogOut: true
    property bool canReboot: true
    property bool canPowerOff: true
    // The blurred wallpaper, and where the panel is on the screen.
    property Item backdrop: null
    property point origin: Qt.point(0, 0)

    readonly property int unit: 72
    readonly property int gap: Theme.space.sm

    signal wifiRequested(bool on)
    signal bluetoothRequested(bool on)
    signal darkRequested(bool on)
    signal doNotDisturbRequested(bool on)
    signal volumeMoved(real volume)
    signal muteRequested(bool muted)
    signal logOutRequested
    signal restartRequested
    signal shutDownRequested

    function focusFirst() {
        wifi.forceActiveFocus();
    }

    function at(item: Item): point {
        return Qt.point(panel.origin.x + item.x, panel.origin.y + item.y);
    }

    implicitWidth: 4 * unit + 3 * gap
    implicitHeight: power.y + power.height

    ControlTile {
        id: wifi
        objectName: "wifiTile"

        kind: ControlCentreTile.Wide
        glyph: "wifi"
        title: qsTr("Wi-Fi")
        subtitle: !panel.wifiAvailable ? qsTr("Unavailable")
                  : !panel.wifiEnabled ? qsTr("Off")
                  : panel.wifiConnected && panel.wifiName !== "" ? panel.wifiName : qsTr("Not Connected")
        enabled: panel.wifiAvailable
        on: panel.wifiEnabled
        backdrop: panel.backdrop
        backdropOffset: panel.at(wifi)
        KeyNavigation.tab: bluetooth
        onRequested: wanted => panel.wifiRequested(wanted)
    }
    ControlTile {
        id: bluetooth
        objectName: "bluetoothTile"

        x: wifi.width + panel.gap
        kind: ControlCentreTile.Wide
        glyph: "bluetooth"
        title: qsTr("Bluetooth")
        subtitle: !panel.bluetoothAvailable ? qsTr("Unavailable")
                  : !panel.bluetoothPowered ? qsTr("Off")
                  : panel.bluetoothConnected > 0 ? qsTr("%n device(s)", "", panel.bluetoothConnected) : qsTr("On")
        enabled: panel.bluetoothAvailable
        on: panel.bluetoothPowered
        backdrop: panel.backdrop
        backdropOffset: panel.at(bluetooth)
        KeyNavigation.tab: darkMode
        onRequested: wanted => panel.bluetoothRequested(wanted)
    }
    ControlTile {
        id: darkMode
        objectName: "darkModeTile"

        y: panel.unit + panel.gap
        kind: ControlCentreTile.Wide
        glyph: "sun"
        title: qsTr("Dark Mode")
        subtitle: panel.dark ? qsTr("On") : qsTr("Off")
        on: panel.dark
        backdrop: panel.backdrop
        backdropOffset: panel.at(darkMode)
        KeyNavigation.tab: doNotDisturb
        onRequested: wanted => panel.darkRequested(wanted)
    }
    ControlTile {
        id: doNotDisturb
        objectName: "doNotDisturbTile"

        x: darkMode.width + panel.gap
        y: darkMode.y
        kind: ControlCentreTile.Wide
        glyph: "moon"
        title: qsTr("Do Not Disturb")
        subtitle: panel.doNotDisturb ? qsTr("On") : qsTr("Off")
        on: panel.doNotDisturb
        backdrop: panel.backdrop
        backdropOffset: panel.at(doNotDisturb)
        KeyNavigation.tab: volumeSlider
        onRequested: wanted => panel.doNotDisturbRequested(wanted)
    }

    // The volume: a slider on a strip as tall as a tile, and a mute button.
    MaterialRect {
        id: sound

        y: 2 * (panel.unit + panel.gap)
        width: 3 * panel.unit + 2 * panel.gap
        height: panel.unit
        radius: Theme.radius.panel
        material: Theme.material.regular
        backdrop: panel.backdrop
        backdropOffset: panel.at(sound)
        opacity: panel.volumeAvailable ? 1 : 0.5

        Label {
            x: Theme.space.md
            y: Theme.space.xs
            textStyle: Theme.type.footnote
            emphasized: true
            color: Theme.color.secondaryLabel
            text: qsTr("Sound")
        }
        Slider {
            id: volumeSlider
            objectName: "volumeSlider"

            x: Theme.space.sm
            y: parent.height - height - Theme.space.xxs
            width: parent.width - 2 * Theme.space.sm
            from: 0
            to: 1
            stepSize: 0.05
            startGlyph: "speakerLow"
            endGlyph: "speaker"
            enabled: panel.volumeAvailable
            activeFocusOnTab: true
            KeyNavigation.tab: mute
            onMoved: panel.volumeMoved(value)

            Accessible.name: qsTr("Volume")

            // Dragging (or an arrow key, which presses it too) sets the value
            // itself: follow the source otherwise, and keep the value when a
            // press begins.
            Binding {
                target: volumeSlider
                property: "value"
                value: panel.volume
                when: !volumeSlider.pressed
                restoreMode: Binding.RestoreNone
            }
        }
    }
    ControlTile {
        id: mute
        objectName: "muteTile"

        x: sound.width + panel.gap
        y: sound.y
        glyph: "speakerSlash"
        title: qsTr("Mute")
        enabled: panel.volumeAvailable
        on: panel.muted
        backdrop: panel.backdrop
        backdropOffset: panel.at(mute)
        KeyNavigation.tab: logOut
        onRequested: wanted => panel.muteRequested(wanted)
    }

    // Log Out, Restart and Shut Down: words, on a strip of their own.
    MaterialRect {
        id: power

        y: 3 * (panel.unit + panel.gap)
        width: panel.implicitWidth
        height: 52
        radius: Theme.radius.panel
        material: Theme.material.regular
        backdrop: panel.backdrop
        backdropOffset: panel.at(power)

        Row {
            anchors.fill: parent

            PowerButton {
                id: logOut
                objectName: "logOutButton"

                text: qsTr("Log Out…")
                enabled: panel.canLogOut
                KeyNavigation.tab: restart
                onClicked: panel.logOutRequested()
            }
            PowerButton {
                id: restart
                objectName: "restartButton"

                text: qsTr("Restart…")
                enabled: panel.canReboot
                KeyNavigation.tab: shutDown
                onClicked: panel.restartRequested()
            }
            PowerButton {
                id: shutDown
                objectName: "shutDownButton"

                text: qsTr("Shut Down…")
                enabled: panel.canPowerOff
                KeyNavigation.tab: wifi
                onClicked: panel.shutDownRequested()
            }
        }
    }

    component PowerButton: Item {
        id: button

        property string text: ""

        signal clicked

        width: power.width / 3
        height: power.height
        activeFocusOnTab: true
        opacity: enabled ? 1 : 0.4

        Accessible.role: Accessible.Button
        Accessible.name: text
        Keys.onSpacePressed: clicked()
        Keys.onReturnPressed: clicked()
        Keys.onEnterPressed: clicked()

        Rectangle {
            anchors.fill: parent
            anchors.margins: Theme.space.xxs
            radius: Theme.radius.md
            color: area.pressed ? Theme.color.fill : "transparent"
            border.width: button.activeFocus ? 2 : 0
            border.color: Theme.color.focusRing
        }
        Label {
            anchors.centerIn: parent
            textStyle: Theme.type.subheadline
            emphasized: true
            text: button.text
        }
        MouseArea {
            id: area

            anchors.fill: parent
            enabled: button.enabled
            onClicked: button.clicked()
        }
    }
}
