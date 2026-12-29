// A status bar menu, as on a Mac: a small frosted card under the icon that
// opened it (its right edge on the icon's, kept on the screen), for one of
// - Wi-Fi: its switch, then the network it is on (or "Not connected"), and
//   a wired network when there is one;
// - Bluetooth: its switch, then the connected devices;
// - Sound: the volume, Mute, and the outputs and microphones to choose from;
// - Battery: the charge, and whether it is charging.
// A card too tall for the screen scrolls.
// It shows the values it is given and asks for changes through its signals;
// StatusMenu.qml connects them to the shell's sources, the tests to their
// own. A switch shows what was asked for at once, and what its source says
// whenever that changes.
//
// Tab goes through the controls, Space flips a switch, the arrow keys move
// the volume.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Item {
    id: panel

    // "wifi", "bluetooth", "sound" or "battery".
    property string kind: ""
    // The icon that opened it, in the screen's coordinates.
    property rect anchor: Qt.rect(0, 0, 0, 0)
    property int screenWidth: width
    property int barHeight: 32
    property int textSize: 13
    property var backdrop: null

    property bool wifiAvailable: true
    property bool wifiEnabled: false
    property string networkKind: "none"
    property string wifiName: ""
    property int wifiStrength: 0
    property bool bluetoothAvailable: true
    property bool bluetoothPowered: false
    property var bluetoothNames: []
    property bool volumeAvailable: true
    property real volume: 0
    property bool muted: false
    // The outputs and microphones, as SoundDevices has them.
    property var outputs: null
    property var inputs: null
    property bool hasBattery: false
    property int batteryPercentage: 0
    property bool batteryLow: false
    property bool charging: false

    signal wifiRequested(bool on)
    signal bluetoothRequested(bool on)
    signal volumeMoved(real volume)
    signal muteRequested(bool muted)
    signal outputChosen(string device)
    signal inputChosen(string device)

    readonly property alias card: card

    // The keyboard goes to the first control.
    function focusFirst() {
        if (kind === "wifi")
            wifiToggle.forceActiveFocus();
        else if (kind === "bluetooth")
            bluetoothToggle.forceActiveFocus();
        else if (kind === "sound")
            volumeSlider.forceActiveFocus();
        else
            card.forceActiveFocus();
    }

    // As it opens: a short fade, no slide (a fade keeps its time under
    // Reduce Motion, as the theme's fades do).
    function appear() {
        fadeIn.restart();
    }

    // Muted: the volume shows empty, until the source says otherwise.
    onMutedChanged: volumeSlider.unmuteAsked = false

    NumberAnimation {
        id: fadeIn

        target: card
        property: "opacity"
        from: 0
        to: 1
        duration: 120
        easing.type: Theme.motion.easeOut
    }

    MaterialRect {
        id: card

        objectName: "menuCard"
        width: Math.round(280 * panel.textSize / 13)
        height: Math.min(content.implicitHeight + 2 * Theme.space.sm, panel.height - y - Theme.space.xs)
        x: Math.max(8, Math.min(panel.screenWidth - 8 - width, panel.anchor.x + panel.anchor.width - width))
        y: panel.barHeight + 4
        radius: Theme.radius.panel
        material: Theme.material.regular
        backdrop: panel.backdrop
        backdropOffset: Qt.point(x, y)
        activeFocusOnTab: false

        Accessible.role: Accessible.PopupMenu

        // A click between the rows stays with the card.
        MouseArea {
            anchors.fill: parent
        }

        Flickable {
            id: scroller

            // What the keyboard goes to scrolls into view.
            readonly property Item keyboardItem: Window.activeFocusItem

            onKeyboardItemChanged: {
                for (let item = keyboardItem; item !== null; item = item.parent) {
                    if (item !== content)
                        continue;
                    const top = keyboardItem.mapToItem(content, 0, 0).y;
                    contentY = Math.max(0, top + keyboardItem.height - height, Math.min(contentY, top));
                }
            }

            anchors.fill: parent
            anchors.margins: Theme.space.xs
            anchors.topMargin: Theme.space.sm
            anchors.bottomMargin: Theme.space.sm
            contentHeight: content.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height
            // The rings around what has the keyboard may stand out a little.
            clip: interactive

            Column {
                id: content

                width: scroller.width

                // Wi-Fi.
                ListRow {
                    id: wifiToggle

                    objectName: "wifiToggle"
                    width: parent.width
                    visible: panel.kind === "wifi"
                    enabled: panel.wifiAvailable
                    text: qsTr("Wi-Fi")
                    accessory: ListRow.Toggle
                    onToggled: panel.wifiRequested(checked)

                    Binding on checked {
                        value: panel.wifiEnabled
                        restoreMode: Binding.RestoreNone
                    }
                }
                ListRow {
                    objectName: "wifiNetwork"
                    width: parent.width
                    visible: panel.kind === "wifi" && panel.wifiEnabled
                    enabled: panel.networkKind === "wifi"
                    focusPolicy: Qt.NoFocus
                    glyph: panel.networkKind !== "wifi" ? "" : panel.wifiStrength >= 67 ? "wifi"
                                                             : panel.wifiStrength >= 34 ? "wifi2" : "wifi1"
                    glyphColor: Theme.color.accent
                    text: panel.networkKind === "wifi" ? panel.wifiName : qsTr("Not connected")
                    accessory: ListRow.Checkmark
                    checked: panel.networkKind === "wifi"
                }
                ListRow {
                    objectName: "ethernetRow"
                    width: parent.width
                    visible: panel.kind === "wifi" && (panel.networkKind === "ethernet" || panel.networkKind === "other")
                    focusPolicy: Qt.NoFocus
                    glyph: "ethernet"
                    glyphColor: Theme.color.accent
                    text: qsTr("Ethernet")
                    value: qsTr("Connected")
                }

                // Bluetooth.
                ListRow {
                    id: bluetoothToggle

                    objectName: "bluetoothToggle"
                    width: parent.width
                    visible: panel.kind === "bluetooth"
                    enabled: panel.bluetoothAvailable
                    text: qsTr("Bluetooth")
                    accessory: ListRow.Toggle
                    onToggled: panel.bluetoothRequested(checked)

                    Binding on checked {
                        value: panel.bluetoothPowered
                        restoreMode: Binding.RestoreNone
                    }
                }
                Repeater {
                    model: panel.kind === "bluetooth" && panel.bluetoothPowered ? panel.bluetoothNames : []

                    ListRow {
                        required property string modelData
                        required property int index

                        objectName: "bluetoothDevice" + index
                        width: content.width
                        focusPolicy: Qt.NoFocus
                        glyph: "bluetooth"
                        glyphColor: Theme.color.accent
                        text: modelData
                    }
                }
                Label {
                    objectName: "noDevices"
                    x: Theme.space.md
                    height: Theme.space.touchTarget
                    visible: panel.kind === "bluetooth" && panel.bluetoothPowered && panel.bluetoothNames.length === 0
                    textStyle: Theme.type.subheadline
                    color: Theme.color.secondaryLabel
                    text: qsTr("No devices connected")
                }

                // Sound.
                Label {
                    x: Theme.space.md
                    height: 28
                    visible: panel.kind === "sound"
                    textStyle: Theme.type.subheadline
                    emphasized: true
                    text: qsTr("Sound")
                }
                Slider {
                    id: volumeSlider

                    // A move while muted has asked for the sound back.
                    property bool unmuteAsked: false

                    objectName: "volumeSlider"
                    x: Theme.space.sm
                    width: parent.width - 2 * Theme.space.sm
                    visible: panel.kind === "sound"
                    enabled: panel.volumeAvailable
                    from: 0
                    to: 1
                    stepSize: 0.05
                    startGlyph: "speakerLow"
                    endGlyph: "speaker"
                    activeFocusOnTab: true
                    onMoved: {
                        if (panel.muted && !unmuteAsked) {
                            unmuteAsked = true;
                            panel.muteRequested(false);
                        }
                        panel.volumeMoved(value);
                    }

                    Accessible.name: qsTr("Volume")

                    Binding {
                        target: volumeSlider
                        property: "value"
                        value: panel.muted ? 0 : panel.volume
                        when: !volumeSlider.pressed
                        restoreMode: Binding.RestoreNone
                    }
                }
                ListRow {
                    objectName: "muteToggle"
                    width: parent.width
                    visible: panel.kind === "sound"
                    enabled: panel.volumeAvailable
                    text: qsTr("Mute")
                    accessory: ListRow.Toggle
                    onToggled: panel.muteRequested(checked)

                    Binding on checked {
                        value: panel.muted
                        restoreMode: Binding.RestoreNone
                    }
                }

                // The outputs, and the microphones when there is one.
                Label {
                    x: Theme.space.md
                    height: 32
                    visible: panel.kind === "sound"
                    verticalAlignment: Text.AlignBottom
                    textStyle: Theme.type.footnote
                    color: Theme.color.secondaryLabel
                    text: qsTr("Output")
                }
                SoundList {
                    id: outputList

                    width: parent.width
                    visible: panel.kind === "sound"
                    kind: "output"
                    devices: panel.outputs
                    noneText: qsTr("No Speakers or Headphones")
                    onChosen: device => panel.outputChosen(device)
                }
                Label {
                    objectName: "inputHeader"
                    x: Theme.space.md
                    height: 32
                    visible: inputList.visible
                    verticalAlignment: Text.AlignBottom
                    textStyle: Theme.type.footnote
                    color: Theme.color.secondaryLabel
                    text: qsTr("Microphone")
                }
                SoundList {
                    id: inputList

                    width: parent.width
                    visible: panel.kind === "sound" && count > 0
                    kind: "input"
                    devices: panel.inputs
                    onChosen: device => panel.inputChosen(device)
                }

                // Battery.
                Item {
                    width: parent.width
                    height: battery.implicitHeight + Theme.space.sm
                    visible: panel.kind === "battery"

                    Column {
                        id: battery

                        x: Theme.space.md
                        spacing: 2

                        Label {
                            textStyle: Theme.type.subheadline
                            emphasized: true
                            text: qsTr("Battery")
                        }
                        Label {
                            objectName: "batteryText"
                            textStyle: Theme.type.title2
                            emphasized: true
                            color: panel.batteryLow ? Theme.color.red : Theme.color.label
                            text: panel.batteryPercentage + "%"
                        }
                        Label {
                            objectName: "batteryState"
                            textStyle: Theme.type.subheadline
                            color: Theme.color.secondaryLabel
                            text: panel.charging ? qsTr("Charging") : qsTr("On battery")
                        }
                        Label {
                            objectName: "batteryLowText"
                            visible: panel.batteryLow && !panel.charging
                            textStyle: Theme.type.subheadline
                            color: Theme.color.red
                            text: qsTr("Low: plug in the power")
                        }
                    }
                }
            }
        }
    }
}
