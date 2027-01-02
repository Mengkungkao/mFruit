// What the status bar shows, as on a Mac's menu bar. On the left, the name
// of the app in front, in bold; before it the window's buttons, while that
// window is in full screen and has no title bar of its own. On the right, in this order:
// - Do Not Disturb, while it is on;
// - Search;
// - Wi-Fi (or the wired network);
// - Bluetooth;
// - Sound;
// - the low-voltage warning;
// - Battery;
// - Control Centre;
// - the date and time, with a dot when notifications have come that nobody
//   has seen;
// - the on-screen keyboard, in the corner.
// Wi-Fi, Bluetooth, Sound and Battery each ask for their menu under them.
// While one is open, moving the pointer onto another of these opens that one
// instead. The others ask for search, the keyboard, Control Centre and
// Notification Centre. It shows the values it is given: StatusBar.qml fills
// them from the shell's sources, the tests from their own.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Item {
    id: bar

    property string appName: ""
    // The window in front is in full screen: its buttons are here. A double
    // click on the name then makes it a window again, as on a title bar.
    property bool windowButtons: false
    // The screen is for fingers.
    property bool touchTargets: false
    property date now: new Date()
    // How the time is written (Qt.formatTime): hours and minutes.
    property string timeFormat: "HH:mm"
    readonly property alias clockText: clockLabel.text
    property int unreadNotifications: 0
    property int textSize: 13
    property int glyphSize: 16
    property bool doNotDisturb: false
    property bool wifiAvailable: false
    property bool wifiEnabled: false
    // "wifi", "ethernet", "other" or "none", as Network says.
    property string networkKind: "none"
    property string wifiName: ""
    property int wifiStrength: 0
    property bool bluetoothAvailable: false
    property bool bluetoothPowered: false
    property int bluetoothConnected: 0
    property bool volumeAvailable: false
    property real volume: 0
    property bool muted: false
    property bool underVoltage: false
    property bool hasBattery: false
    property int batteryPercentage: 0
    property bool batteryLow: false
    property bool charging: false
    property bool keyboardAvailable: false
    property bool keyboardVisible: false
    // What is open from the bar: "wifi", "bluetooth", "sound", "battery",
    // "controlCentre", "notifications", or none.
    property string openItem: ""

    readonly property int buttonHeight: height - 8
    // Too narrow for everything (the Whisplay HAT Plus: 480): the date and
    // the battery's number are left out; the battery's menu has the number.
    readonly property bool narrow: width < 600
    readonly property var menuKinds: ["wifi", "bluetooth", "sound", "battery"]

    signal menuRequested(string kind, rect anchor)
    signal searchRequested
    signal keyboardRequested
    signal controlCentreRequested
    signal notificationsRequested
    signal closeRequested
    signal minimizeRequested
    signal restoreRequested
    // The icons have moved: one came or went, or the bar changed size.
    signal laidOut

    function ask(kind: string, button: Item) {
        const corner = button.mapToItem(bar, 0, 0);
        menuRequested(kind, Qt.rect(corner.x, corner.y, button.width, button.height));
    }
    // The pointer has come onto a menu's icon: while another menu is open,
    // this one opens instead.
    function hoverOver(kind: string, button: StatusButton) {
        if (button.hovered && menuKinds.indexOf(openItem) >= 0 && openItem !== kind)
            ask(kind, button);
    }

    WindowButtons {
        id: windowButtons

        x: 6
        height: parent.height
        visible: bar.windowButtons
        factor: bar.glyphSize / 16
        touchTargets: bar.touchTargets
        room: icons.x - x
        onCloseRequested: bar.closeRequested()
        onMinimizeRequested: bar.minimizeRequested()
        onRestoreRequested: bar.restoreRequested()
        onVisibleChanged: bar.laidOut()
        onWidthChanged: bar.laidOut()
    }

    Label {
        id: appLabel

        objectName: "appName"
        x: windowButtons.visible ? windowButtons.x + windowButtons.width + 6 : 16
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(0, icons.x - 16 - x)
        textStyle: Theme.type.subheadline
        font.pixelSize: bar.textSize
        lineHeight: bar.textSize + 4
        emphasized: true
        elide: Text.ElideRight
        text: bar.appName

        MouseArea {
            anchors.fill: parent
            enabled: bar.windowButtons
            onDoubleClicked: bar.restoreRequested()
        }
    }

    Row {
        id: icons

        anchors.right: keyboardButton.visible ? keyboardButton.left : parent.right
        anchors.rightMargin: keyboardButton.visible ? 2 : 8
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2

        onPositioningComplete: bar.laidOut()
        onXChanged: bar.laidOut()

        Item {
            objectName: "doNotDisturbIndicator"
            width: bar.glyphSize + 12
            height: bar.buttonHeight
            visible: bar.doNotDisturb

            Accessible.role: Accessible.Indicator
            Accessible.name: qsTr("Do Not Disturb")

            Glyph {
                anchors.centerIn: parent
                name: "bellSlash"
                size: bar.glyphSize
                color: Theme.color.label
            }
        }

        StatusButton {
            objectName: "searchButton"
            height: bar.buttonHeight
            onClicked: bar.searchRequested()

            Accessible.name: qsTr("Search")

            Glyph {
                name: "search"
                size: bar.glyphSize
                color: Theme.color.label
            }
        }

        StatusButton {
            id: wifiButton

            readonly property bool wired: bar.networkKind === "ethernet" || bar.networkKind === "other"

            objectName: "wifiButton"
            height: bar.buttonHeight
            visible: bar.wifiAvailable || bar.networkKind !== "none"
            highlighted: bar.openItem === "wifi"
            onClicked: bar.ask("wifi", wifiButton)
            onHoveredChanged: bar.hoverOver("wifi", wifiButton)

            Accessible.name: bar.networkKind === "wifi" ? qsTr("Wi-Fi %1, signal %2%").arg(bar.wifiName).arg(bar.wifiStrength)
                           : wired ? qsTr("Wired network") : bar.wifiEnabled ? qsTr("Wi-Fi, not connected")
                           : qsTr("Wi-Fi off")

            // Wi-Fi: the arcs the signal reaches, over a faint full Wi-Fi;
            // the whole glyph faint while not connected.
            Item {
                objectName: "wifiGlyph"
                width: bar.glyphSize
                height: bar.glyphSize
                visible: !wifiButton.wired
                opacity: bar.networkKind === "wifi" ? 1 : 0.45

                Glyph {
                    name: "wifi"
                    size: bar.glyphSize
                    color: bar.networkKind === "wifi" ? Theme.color.tertiaryLabel : Theme.color.label
                }
                Glyph {
                    visible: bar.networkKind === "wifi"
                    name: bar.wifiStrength >= 67 ? "wifi" : bar.wifiStrength >= 34 ? "wifi2" : "wifi1"
                    size: bar.glyphSize
                    color: Theme.color.label
                }
            }
            Glyph {
                visible: wifiButton.wired
                name: "ethernet"
                size: bar.glyphSize
                color: Theme.color.label
            }
        }

        StatusButton {
            id: bluetoothButton

            objectName: "bluetoothButton"
            height: bar.buttonHeight
            visible: bar.bluetoothAvailable
            highlighted: bar.openItem === "bluetooth"
            onClicked: bar.ask("bluetooth", bluetoothButton)
            onHoveredChanged: bar.hoverOver("bluetooth", bluetoothButton)

            Accessible.name: !bar.bluetoothPowered ? qsTr("Bluetooth off")
                           : bar.bluetoothConnected > 0 ? qsTr("Bluetooth, %n device(s) connected", "", bar.bluetoothConnected)
                           : qsTr("Bluetooth on")

            Glyph {
                objectName: "bluetoothGlyph"
                name: "bluetooth"
                size: bar.glyphSize
                // Bright with a device connected, softer when only on, faint
                // when off.
                color: bar.bluetoothConnected > 0 ? Theme.color.label : Theme.color.secondaryLabel
                opacity: bar.bluetoothPowered ? 1 : 0.45
            }
        }

        StatusButton {
            id: soundButton

            objectName: "soundButton"
            height: bar.buttonHeight
            visible: bar.volumeAvailable
            highlighted: bar.openItem === "sound"
            onClicked: bar.ask("sound", soundButton)
            onHoveredChanged: bar.hoverOver("sound", soundButton)

            Accessible.name: bar.muted ? qsTr("Sound off") : qsTr("Volume %1%").arg(Math.round(bar.volume * 100))

            Glyph {
                name: bar.muted || bar.volume <= 0.005 ? "speakerSlash" : bar.volume < 0.5 ? "speakerLow" : "speaker"
                size: bar.glyphSize
                color: Theme.color.label
            }
        }

        Item {
            objectName: "underVoltageIndicator"
            width: bar.glyphSize + 12
            height: bar.buttonHeight
            visible: bar.underVoltage

            Accessible.role: Accessible.AlertMessage
            Accessible.name: qsTr("Low voltage: the power supply cannot give enough current")

            Glyph {
                anchors.centerIn: parent
                name: "bolt"
                size: bar.glyphSize
                color: Theme.color.orange
            }
        }

        StatusButton {
            id: batteryButton

            objectName: "batteryButton"
            height: bar.buttonHeight
            visible: bar.hasBattery
            highlighted: bar.openItem === "battery"
            onClicked: bar.ask("battery", batteryButton)
            onHoveredChanged: bar.hoverOver("battery", batteryButton)

            Accessible.name: bar.charging ? qsTr("Battery %1%, charging").arg(bar.batteryPercentage)
                                          : qsTr("Battery %1%").arg(bar.batteryPercentage)

            Label {
                anchors.verticalCenter: parent.verticalCenter
                visible: !bar.narrow
                textStyle: Theme.type.footnote
                font.pixelSize: bar.textSize - 1
                lineHeight: bar.textSize + 3
                color: bar.batteryLow ? Theme.color.red : Theme.color.label
                text: bar.batteryPercentage + "%"
            }

            // The battery: its outline, and the charge inside it.
            Item {
                width: bar.glyphSize + 4
                height: bar.glyphSize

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
                    width: Math.max(unit, 14 * unit * Math.min(bar.batteryPercentage, 100) / 100)
                    height: 6 * unit
                    radius: unit
                    color: bar.batteryLow ? Theme.color.red : bar.charging ? Theme.color.green : Theme.color.label
                }
            }
        }

        StatusButton {
            objectName: "controlCentreButton"
            height: bar.buttonHeight
            highlighted: bar.openItem === "controlCentre"
            onClicked: bar.controlCentreRequested()

            Accessible.name: qsTr("Control Centre")

            Glyph {
                name: "switches"
                size: bar.glyphSize
                color: Theme.color.label
            }
        }

        StatusButton {
            objectName: "clockButton"
            height: bar.buttonHeight
            highlighted: bar.openItem === "notifications"
            onClicked: bar.notificationsRequested()

            Accessible.name: qsTr("Notification Centre, %1").arg(clockLabel.text)

            Label {
                id: clockLabel

                objectName: "clockLabel"
                anchors.verticalCenter: parent.verticalCenter
                textStyle: Theme.type.subheadline
                font.pixelSize: bar.textSize
                lineHeight: bar.textSize + 4
                emphasized: true
                text: (bar.narrow ? "" : Qt.formatDate(bar.now, "ddd d MMM") + "  ")
                      + Qt.formatTime(bar.now, bar.timeFormat)
            }

            // Notifications nobody has seen yet.
            Rectangle {
                objectName: "unreadDot"
                anchors.verticalCenter: parent.verticalCenter
                width: 7
                height: 7
                radius: Theme.radius.pill
                color: Theme.color.accent
                visible: bar.unreadNotifications > 0

                Accessible.role: Accessible.Indicator
                Accessible.name: qsTr("%n new notification(s)", "", bar.unreadNotifications)
            }
        }
    }

    // In the corner, where it is found without aiming: it is pressed again
    // and again, to open the keyboard and to close it. The place to press
    // goes to the screen's very edges, and is wide enough for a finger.
    StatusButton {
        id: keyboardButton

        objectName: "keyboardButton"
        anchors.right: parent.right
        width: !bar.touchTargets ? Math.max(48, Math.round(bar.height * 1.5)) : bar.narrow ? 64 : 72
        height: bar.height
        inset: 4
        visible: bar.keyboardAvailable
        highlighted: bar.keyboardVisible
        onClicked: bar.keyboardRequested()

        Accessible.name: bar.keyboardVisible ? qsTr("Hide the on-screen keyboard")
                                             : qsTr("Show the on-screen keyboard")

        Glyph {
            name: "keyboard"
            size: bar.touchTargets ? 26 : bar.glyphSize + 4
            color: Theme.color.label
        }
    }
}
