// Control Centre's tiles, laid out as on the Gallery's Control Centre page:
// Wi-Fi and Bluetooth wide on the left, the moon (Dark Mode) and the bell
// (Do Not Disturb) beside them, then levels as tall as both rows: the
// screen's brightness, only when it has a backlight, and the volume, whose
// speaker mutes. Log Out, Restart and Shut Down are under all of it. It
// shows the values it is given and asks for changes through its signals;
// ControlCentre.qml connects them to the shell's sources, the tests to
// their own.
//
// Tab goes through Wi-Fi, Bluetooth, Dark Mode, Do Not Disturb, the levels
// and the power buttons; Space flips a switch or mutes, the arrow keys move
// a level, and Space or Enter press a power button.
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
    // The screen has a backlight, and how bright it is, from 0 to 1.
    property bool brightnessAvailable: false
    property real brightness: 0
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
    signal brightnessMoved(real brightness)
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

    implicitWidth: volumeSlider.x + volumeSlider.width
    implicitHeight: power.y + power.height

    // Muted: the volume shows empty, until the source says otherwise.
    onMutedChanged: volumeSlider.unmuteAsked = false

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

        y: panel.unit + panel.gap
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

        x: wifi.width + panel.gap
        glyph: "moon"
        title: qsTr("Dark Mode")
        on: panel.dark
        backdrop: panel.backdrop
        backdropOffset: panel.at(darkMode)
        KeyNavigation.tab: doNotDisturb
        onRequested: wanted => panel.darkRequested(wanted)
    }
    ControlTile {
        id: doNotDisturb
        objectName: "doNotDisturbTile"

        x: darkMode.x
        y: bluetooth.y
        glyph: checked ? "bellSlash" : "bell"
        title: qsTr("Do Not Disturb")
        on: panel.doNotDisturb
        backdrop: panel.backdrop
        backdropOffset: panel.at(doNotDisturb)
        KeyNavigation.tab: panel.brightnessAvailable ? brightnessSlider : volumeSlider
        onRequested: wanted => panel.doNotDisturbRequested(wanted)
    }

    // The levels: dragging sets them, and while one is dragged it does not
    // follow its source.
    ControlCentreTile {
        id: brightnessSlider
        objectName: "brightnessSlider"

        x: darkMode.x + darkMode.width + panel.gap
        kind: ControlCentreTile.Slider
        glyph: "sun"
        title: qsTr("Brightness")
        visible: panel.brightnessAvailable
        backdrop: panel.backdrop
        backdropOffset: panel.at(brightnessSlider)
        KeyNavigation.tab: volumeSlider
        onMoved: panel.brightnessMoved(value)

        Binding {
            target: brightnessSlider
            property: "value"
            value: panel.brightness
            when: !brightnessSlider.dragging
            restoreMode: Binding.RestoreNone
        }
    }
    ControlCentreTile {
        id: volumeSlider
        objectName: "volumeSlider"

        // A move while muted has asked for the sound back.
        property bool unmuteAsked: false

        x: panel.brightnessAvailable ? brightnessSlider.x + brightnessSlider.width + panel.gap : brightnessSlider.x
        kind: ControlCentreTile.Slider
        // As the status bar's, which shows the same level.
        glyph: panel.muted || panel.volume <= 0.005 ? "speakerSlash" : panel.volume < 0.5 ? "speakerLow" : "speaker"
        title: qsTr("Volume")
        enabled: panel.volumeAvailable
        opacity: enabled ? 1 : 0.5
        backdrop: panel.backdrop
        backdropOffset: panel.at(volumeSlider)
        KeyNavigation.tab: logOut
        onMoved: {
            if (panel.muted && !unmuteAsked) {
                unmuteAsked = true;
                panel.muteRequested(false);
            }
            panel.volumeMoved(value);
        }
        // The speaker, or Space: mute, or the sound back.
        onGlyphTapped: panel.muteRequested(!panel.muted)

        Binding {
            target: volumeSlider
            property: "value"
            value: panel.muted ? 0 : panel.volume
            when: !volumeSlider.dragging
            restoreMode: Binding.RestoreNone
        }
    }

    // Log Out, Restart and Shut Down: words, on a strip of their own.
    MaterialRect {
        id: power

        y: 2 * (panel.unit + panel.gap)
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
