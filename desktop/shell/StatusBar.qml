// The status bar along the top of one screen: the time on the left, with a
// dot when notifications have come that nobody has seen; Do Not Disturb,
// Wi-Fi or a wired network, Bluetooth, the volume and the power on the
// right. It keeps maximised apps below it (its exclusive zone) and sits on
// the top layer, over them. The values come from the MFruit.Shell
// singletons, which follow D-Bus signals and the sound server's events.
//
// A tap on its left half asks for Notification Centre, on its right half
// for Control Centre.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

ShellWindow {
    id: root

    required property date now
    readonly property int glyphSize: 16

    signal notificationsRequested
    signal controlCentreRequested

    scope: "mfruit-shell-status-bar"
    title: "mfruit-shell status bar"
    layer: ShellWindow.TopLayer
    edges: ShellWindow.TopEdge | ShellWindow.LeftEdge | ShellWindow.RightEdge
    exclusiveZone: height
    width: Screen.width
    height: Theme.type.subheadline.lineHeight + 2 * Theme.space.xs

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

    // The two halves, for taps. MouseAreas under the rest, which takes none.
    MouseArea {
        objectName: "notificationsArea"

        width: parent.width / 2
        height: parent.height
        onClicked: root.notificationsRequested()
    }
    MouseArea {
        objectName: "controlCentreArea"

        x: parent.width / 2
        width: parent.width - x
        height: parent.height
        onClicked: root.controlCentreRequested()
    }

    Label {
        id: clock

        anchors.left: parent.left
        anchors.leftMargin: Theme.space.md
        anchors.verticalCenter: parent.verticalCenter
        textStyle: Theme.type.subheadline
        emphasized: true
        color: Theme.color.label
        text: Qt.formatTime(root.now, Qt.locale().timeFormat(Locale.ShortFormat).replace(/[:.]ss?/, ""))
    }

    // Notifications nobody has seen yet.
    Rectangle {
        anchors.left: clock.right
        anchors.leftMargin: Theme.space.xs
        anchors.verticalCenter: parent.verticalCenter
        width: 7
        height: 7
        radius: Theme.radius.pill
        color: Theme.color.accent
        visible: Notifications.unread > 0

        Accessible.role: Accessible.Indicator
        Accessible.name: qsTr("%n new notification(s)", "", Notifications.unread)
    }

    Row {
        id: icons

        anchors.right: parent.right
        anchors.rightMargin: Theme.space.md
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.space.xs

        Glyph {
            name: "bellSlash"
            size: root.glyphSize
            color: Theme.color.label
            visible: Notifications.doNotDisturb

            Accessible.role: Accessible.Indicator
            Accessible.name: qsTr("Do Not Disturb")
        }

        // Wi-Fi: the arcs the signal reaches, over a faint full wifi.
        Item {
            width: root.glyphSize
            height: root.glyphSize
            visible: Network.kind === "wifi"

            Accessible.role: Accessible.Indicator
            Accessible.name: qsTr("Wi-Fi %1, signal %2%").arg(Network.name).arg(Network.strength)

            Glyph {
                name: "wifi"
                size: root.glyphSize
                color: Theme.color.tertiaryLabel
            }
            Glyph {
                name: Network.strength >= 67 ? "wifi" : Network.strength >= 34 ? "wifi2" : "wifi1"
                size: root.glyphSize
                color: Theme.color.label
            }
        }

        Glyph {
            name: "ethernet"
            size: root.glyphSize
            color: Theme.color.label
            visible: Network.kind === "ethernet" || Network.kind === "other"

            Accessible.role: Accessible.Indicator
            Accessible.name: qsTr("Connected to %1").arg(Network.name)
        }

        Glyph {
            name: "bluetooth"
            size: root.glyphSize
            // Bright with a device connected, faint when only on.
            color: Bluetooth.connected > 0 ? Theme.color.label : Theme.color.secondaryLabel
            visible: Bluetooth.powered

            Accessible.role: Accessible.Indicator
            Accessible.name: Bluetooth.connected > 0 ? qsTr("Bluetooth, %n device(s) connected", "", Bluetooth.connected)
                                                     : qsTr("Bluetooth on")
        }

        Glyph {
            name: Volume.muted || Volume.volume <= 0.005 ? "speakerSlash" : Volume.volume < 0.5 ? "speakerLow" : "speaker"
            size: root.glyphSize
            color: Theme.color.label
            visible: Volume.available

            Accessible.role: Accessible.Indicator
            Accessible.name: Volume.muted ? qsTr("Sound off") : qsTr("Volume %1%").arg(Math.round(Volume.volume * 100))
        }

        Glyph {
            name: "bolt"
            size: root.glyphSize
            color: Theme.color.orange
            visible: Power.underVoltage

            Accessible.role: Accessible.AlertMessage
            Accessible.name: qsTr("Low voltage: the power supply cannot give enough current")
        }

        Label {
            anchors.verticalCenter: parent.verticalCenter
            textStyle: Theme.type.footnote
            color: Power.batteryLow ? Theme.color.red : Theme.color.label
            text: Power.percentage + "%"
            visible: Power.hasBattery
        }

        // The battery: its outline, and the charge inside it.
        Item {
            width: root.glyphSize + 4
            height: root.glyphSize
            visible: Power.hasBattery

            Accessible.role: Accessible.Indicator
            Accessible.name: Power.charging ? qsTr("Battery %1%, charging").arg(Power.percentage)
                                            : qsTr("Battery %1%").arg(Power.percentage)

            Glyph {
                id: battery

                name: "battery"
                size: parent.width
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.color.secondaryLabel
            }
            Rectangle {
                // The box from (4, 9) to (18, 15) on the glyph's 24-pixel grid.
                readonly property real unit: battery.size / 24

                x: 4 * unit
                y: (parent.height - battery.size) / 2 + 9 * unit
                width: Math.max(unit, 14 * unit * Math.min(Power.percentage, 100) / 100)
                height: 6 * unit
                radius: unit
                color: Power.batteryLow ? Theme.color.red : Power.charging ? Theme.color.green : Theme.color.label
            }
        }
    }

    Component.onCompleted: console.info("mfruit-shell: status bar on " + Screen.name)
}
