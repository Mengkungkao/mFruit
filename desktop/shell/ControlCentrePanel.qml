// Control Centre's card: Wi-Fi and Bluetooth in one block, Do Not Disturb,
// Dark Mode and, with several screens, Screens beside it, then the levels as
// wide tracks (the screen's brightness only when it has a backlight, and the
// volume, whose speaker mutes), and Lock, Rest, which turns the screen off,
// and Power.
//
// Three buttons have more to choose from: Power (Log Out, Restart and Shut
// Down), Screens (how they work together) and the chevron beside the volume
// (the output and the microphone). Each turns the card to a page of its own,
// with a button back, so that the card never grows past the screen.
//
// Where things are follows the room there is (form): a small card on a large
// screen; on a small one the card is as wide as the screen and its buttons as
// tall as they can be, for a finger, in one column when it is upright and in
// two halves when it lies.
//
// It shows the values it is given and asks for changes through its signals;
// ControlCentre.qml connects them to the shell's sources, the tests to their
// own. Tab goes through the buttons in the order they are in; Space flips a
// switch, mutes, or presses a button, and the arrow keys move a level.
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
    // The outputs and microphones there are, as SoundDevices has them.
    property var outputs: null
    property var inputs: null
    // The screen has a backlight, and how bright it is, from 0 to 1.
    property bool brightnessAvailable: false
    property real brightness: 0
    // How several screens work together (Displays.arrangements); empty with
    // one.
    property var arrangements: []
    // The screens' shapes and places, for its pictures (Displays.shapes).
    property var screenShapes: []
    // The screens can turn off.
    property bool canLock: false
    property bool canRest: false
    property bool canLogOut: true
    property bool canReboot: true
    property bool canPowerOff: true
    // The blurred wallpaper, and where the panel is on the screen.
    property Item backdrop: null
    property point origin: Qt.point(0, 0)

    // The room there is: a page whose list is longer scrolls.
    property real maxWidth: 348
    property real maxHeight: Infinity
    // The page that is open: "power", "screens", "sound" or "".
    property string page: ""
    // How it is laid out: "card", "tall" or "wide".
    readonly property string form: maxWidth >= 700 ? "card" : maxWidth > maxHeight ? "wide" : "tall"
    // Nothing moves.
    readonly property bool settled: !heightMoves.running && main.opacity === (page === "" ? 1 : 0)

    readonly property int padding: Theme.space.sm
    readonly property int gap: form === "card" ? 10 : Theme.space.sm
    readonly property int levels: brightnessAvailable ? 2 : 1
    readonly property int rows: form === "wide" ? 3 : 3 + levels
    // How tall a row is: what fits, within reason.
    readonly property int row: {
        const room = Math.floor((maxHeight - 2 * padding - (rows - 1) * gap) / rows);
        return form === "card" ? Math.max(52, Math.min(66, room))
                               : Math.max(60, Math.min(form === "wide" ? 116 : 96, room));
    }
    readonly property int circle: form === "card" ? 36 : 48
    readonly property bool severalScreens: arrangements.length > 0

    signal wifiRequested(bool on)
    signal bluetoothRequested(bool on)
    signal darkRequested(bool on)
    signal doNotDisturbRequested(bool on)
    signal volumeMoved(real volume)
    signal brightnessMoved(real brightness)
    signal muteRequested(bool muted)
    signal outputChosen(string device)
    signal inputChosen(string device)
    signal arrangementChosen(string value)
    signal lockRequested
    signal restRequested
    signal logOutRequested
    signal restartRequested
    signal shutDownRequested

    // The card in twelve columns: where one starts, and how wide some are.
    function columnAt(column: int): real {
        return column * (main.width + gap) / 12;
    }
    function across(columns: int): real {
        return columns * (main.width + gap) / 12 - gap;
    }
    function rowAt(index: int): real {
        return index * (row + gap);
    }
    function down(count: int): real {
        return count * (row + gap) - gap;
    }

    function focusFirst() {
        (page === "" ? wifi : pages.item as CentrePage)?.forceActiveFocus();
    }

    // Opens the page for how the screens work together, if there are several.
    function focusScreens() {
        if (severalScreens)
            open("screens");
        else
            focusFirst();
    }

    function open(wanted: string) {
        pages.shown = wanted;
        page = wanted;
        (pages.item as CentrePage)?.focusFirst();
    }

    // Back from a page, with the keyboard on the button that opened it; false
    // if none is open.
    function back(): bool {
        if (page === "")
            return false;
        const opener = page === "power" ? power : page === "sound" ? soundMore : screens.visible ? screens : wifi;
        page = "";
        opener.forceActiveFocus();
        return true;
    }

    // As it is when it opens: no page, and nothing moving.
    function reset() {
        heightMoves.enabled = false;
        fade.enabled = false;
        page = "";
        pages.shown = "";
        fade.enabled = true;
        heightMoves.enabled = true;
    }

    // The other screen went while its page was open.
    onSeveralScreensChanged: if (!severalScreens && page === "screens")
        back()

    implicitWidth: form === "card" ? 348 : maxWidth
    // A page is as tall as the card, or taller; one with little on it makes
    // the card smaller.
    implicitHeight: {
        const sheet = page === "" ? null : pages.item as CentrePage;
        const wanted = sheet === null ? down(rows) : sheet.small ? sheet.implicitHeight
                                                                 : Math.max(down(rows), sheet.implicitHeight);
        return Math.min(maxHeight, 2 * padding + wanted);
    }

    Behavior on implicitHeight {
        id: heightMoves

        readonly property bool running: moving.running

        NumberAnimation {
            id: moving

            duration: Theme.motion.medium
            easing.type: Theme.motion.easeOut
        }
    }

    MaterialRect {
        anchors.fill: parent
        radius: Theme.radius.sheet
        material: Theme.material.regular
        backdrop: panel.backdrop
        backdropOffset: panel.origin
    }
    // Taps between the buttons stay with the card.
    MouseArea {
        anchors.fill: parent
    }

    Item {
        id: main
        objectName: "main"

        x: panel.padding
        y: panel.padding
        width: panel.width - 2 * panel.padding
        height: panel.height - 2 * panel.padding
        // Nothing of it is seen beside the card while that gets smaller.
        clip: heightMoves.running
        enabled: panel.page === ""
        visible: opacity > 0
        opacity: panel.page === "" ? 1 : 0

        Behavior on opacity {
            id: fade

            NumberAnimation {
                duration: Theme.motion.fast
            }
        }

        CentreSurface {
            id: network
            objectName: "network"

            width: panel.across(6)
            height: panel.down(2)

            CentreButton {
                id: wifi
                objectName: "wifiTile"

                width: parent.width
                height: parent.height / 2
                raised: false
                circleSize: panel.circle
                checkable: true
                glyph: "wifi"
                title: qsTr("Wi-Fi")
                subtitle: !panel.wifiAvailable ? qsTr("Unavailable")
                          : !panel.wifiEnabled ? qsTr("Off")
                          : panel.wifiConnected && panel.wifiName !== "" ? panel.wifiName : qsTr("Not Connected")
                enabled: panel.wifiAvailable
                on: panel.wifiEnabled
                onRequested: wanted => panel.wifiRequested(wanted)
            }
            CentreButton {
                id: bluetooth
                objectName: "bluetoothTile"

                y: parent.height / 2
                width: parent.width
                height: parent.height / 2
                raised: false
                circleSize: panel.circle
                checkable: true
                glyph: "bluetooth"
                title: qsTr("Bluetooth")
                subtitle: !panel.bluetoothAvailable ? qsTr("Unavailable")
                          : !panel.bluetoothPowered ? qsTr("Off")
                          : panel.bluetoothConnected === 1 ? qsTr("1 device")
                          : panel.bluetoothConnected > 1 ? qsTr("%1 devices").arg(panel.bluetoothConnected) : qsTr("On")
                enabled: panel.bluetoothAvailable
                on: panel.bluetoothPowered
                onRequested: wanted => panel.bluetoothRequested(wanted)
            }
        }

        // Beside the block: over each other, or in a row when it lies.
        CentreButton {
            id: doNotDisturb
            objectName: "doNotDisturbTile"

            x: panel.columnAt(6)
            width: panel.across(panel.form !== "wide" ? 6 : panel.severalScreens ? 2 : 3)
            height: panel.row
            stacked: panel.form === "wide"
            circleSize: stacked ? panel.circle - 8 : panel.circle
            checkable: true
            glyph: checked ? "bellSlash" : "bell"
            title: qsTr("Do Not Disturb")
            on: panel.doNotDisturb
            onRequested: wanted => panel.doNotDisturbRequested(wanted)
        }
        CentreButton {
            id: darkMode
            objectName: "darkModeTile"

            x: panel.columnAt(panel.form !== "wide" ? 6 : panel.severalScreens ? 8 : 9)
            y: panel.rowAt(panel.form === "wide" ? 0 : 1)
            width: panel.across(panel.form === "wide" ? (panel.severalScreens ? 2 : 3) : panel.severalScreens ? 3 : 6)
            height: panel.row
            stacked: panel.form === "wide" || panel.severalScreens
            circleSize: stacked ? panel.circle - 8 : panel.circle
            checkable: true
            glyph: "moon"
            title: qsTr("Dark Mode")
            on: panel.dark
            onRequested: wanted => panel.darkRequested(wanted)
        }
        CentreButton {
            id: screens
            objectName: "screensButton"

            x: panel.columnAt(panel.form === "wide" ? 10 : 9)
            y: darkMode.y
            width: panel.across(panel.form === "wide" ? 2 : 3)
            height: panel.row
            visible: panel.severalScreens
            stacked: true
            circleSize: panel.circle - 8
            glyph: "display"
            title: qsTr("Screens")
            onClicked: panel.open("screens")
        }

        CentreLevel {
            id: brightness
            objectName: "brightnessSlider"

            x: panel.form === "wide" ? panel.columnAt(6) : 0
            y: panel.rowAt(panel.form === "wide" ? 1 : 2)
            width: panel.across(panel.form === "wide" ? 6 : 12)
            height: panel.row
            visible: panel.brightnessAvailable
            glyph: "sun"
            title: qsTr("Brightness")
            source: panel.brightness
            onMoved: panel.brightnessMoved(value)
        }
        CentreLevel {
            id: volume
            objectName: "volumeSlider"

            // A move while muted has asked for the sound back.
            property bool unmuteAsked: false

            x: brightness.x
            y: brightness.y + (panel.brightnessAvailable ? panel.row + panel.gap : 0)
            width: brightness.width
            height: panel.form === "wide" ? panel.down(3) - y : panel.row
            // As the status bar's, which shows the same level.
            glyph: panel.muted || panel.volume <= 0.005 ? "speakerSlash" : panel.volume < 0.5 ? "speakerLow" : "speaker"
            title: qsTr("Sound")
            source: panel.muted ? 0 : panel.volume
            onMoved: {
                if (!panel.volumeAvailable)
                    return;
                if (panel.muted && !unmuteAsked) {
                    unmuteAsked = true;
                    panel.muteRequested(false);
                }
                panel.volumeMoved(value);
            }
            // The speaker, or Space: mute, or the sound back.
            onGlyphTapped: if (panel.volumeAvailable)
                panel.muteRequested(!panel.muted)

            CentreChevron {
                id: soundMore
                objectName: "soundButton"

                y: (volume.height - height) / 2
                Accessible.name: qsTr("Output and Microphone")
                onClicked: panel.open("sound")
            }
        }

        // Lock, Rest and Power: as many as there are share the row.
        CentreButton {
            id: lock
            objectName: "lockButton"

            visible: panel.canLock
            y: bottom.y
            width: bottom.share
            height: panel.row
            stacked: true
            circleSize: panel.circle - 8
            glyph: "lock"
            title: qsTr("Lock")
            onClicked: panel.lockRequested()
        }
        CentreButton {
            id: rest
            objectName: "restButton"

            visible: panel.canRest
            x: panel.canLock ? bottom.share + panel.gap : 0
            y: bottom.y
            width: bottom.share
            height: panel.row
            stacked: true
            circleSize: panel.circle - 8
            drawing: "rest"
            title: qsTr("Rest")
            onClicked: panel.restRequested()
        }
        CentreButton {
            id: power
            objectName: "powerButton"

            x: bottom.width - width
            y: bottom.y
            width: bottom.share
            height: panel.row
            stacked: true
            circleSize: panel.circle - 8
            drawing: "power"
            title: qsTr("Power")
            onClicked: panel.open("power")
        }
        Item {
            id: bottom

            readonly property int count: 1 + (panel.canLock ? 1 : 0) + (panel.canRest ? 1 : 0)
            readonly property real share: (width - (count - 1) * panel.gap) / count

            y: panel.rowAt(panel.rows - 1)
            width: panel.across(panel.form === "wide" ? 6 : 12)
        }
    }

    // Muted: the volume shows empty, until the source says otherwise.
    onMutedChanged: volume.unmuteAsked = false

    Loader {
        id: pages

        // The page shown, also while it fades out.
        property string shown: ""

        x: panel.padding
        y: panel.padding
        width: main.width
        height: panel.height - 2 * panel.padding
        enabled: panel.page !== ""
        visible: opacity > 0
        opacity: 1 - main.opacity
        sourceComponent: shown === "power" ? powerPage : shown === "screens" ? screensPage
                         : shown === "sound" ? soundPage : null
        onVisibleChanged: if (!visible && panel.page === "")
            shown = ""
    }

    component CentreChevron: Item {
        id: chevron

        property string glyph: "chevronRight"

        signal clicked

        width: Theme.space.touchTarget
        height: width
        activeFocusOnTab: true

        Accessible.role: Accessible.Button
        Accessible.onPressAction: clicked()
        Keys.onSpacePressed: clicked()
        Keys.onReturnPressed: clicked()
        Keys.onEnterPressed: clicked()

        Rectangle {
            anchors.centerIn: parent
            width: 36
            height: width
            radius: width / 2
            color: chevronArea.pressed ? Theme.color.accent : Theme.color.fill
            border.width: chevron.activeFocus ? 2 : 0
            border.color: Theme.color.focusRing

            Glyph {
                anchors.centerIn: parent
                name: chevron.glyph
                size: 18
            }
        }
        MouseArea {
            id: chevronArea

            anchors.fill: parent
            onClicked: chevron.clicked()
        }
    }

    // A page: the button back and its title, and what there is to choose.
    component CentrePage: FocusScope {
        id: sheet

        property string title: ""
        // The card gets as small as the page is.
        property bool small: false
        default property alias content: room.data
        readonly property alias room: room

        // The keyboard at the first thing to choose.
        function focusFirst() {
            forceActiveFocus();
        }

        CentreChevron {
            id: backButton
            objectName: "backButton"

            glyph: "chevronLeft"
            Accessible.name: qsTr("Back")
            onClicked: panel.back()
        }
        Label {
            x: backButton.width + Theme.space.xs
            width: parent.width - x
            height: backButton.height
            verticalAlignment: Text.AlignVCenter
            textStyle: Theme.type.headline
            elide: Text.ElideRight
            text: sheet.title
        }
        Item {
            id: room

            y: backButton.height + Theme.space.xs
            width: parent.width
            height: sheet.height - y
        }
    }

    // Each asks first (ControlCentre.qml).
    Component {
        id: powerPage

        CentrePage {
            id: powerSheet

            // Three round buttons in the middle, as on the screen that the
            // HAT's button opens.
            readonly property int circle: panel.form === "card" ? 44 : 52
            readonly property real share: Math.min(104, (room.width - 2 * panel.gap) / 3)

            function focusFirst() {
                (panel.canLogOut ? logOut : panel.canReboot ? restart : shutDown).forceActiveFocus();
            }

            title: qsTr("Power")
            small: true
            implicitHeight: room.y + choices.height

            Row {
                id: choices

                anchors.horizontalCenter: parent.horizontalCenter
                spacing: panel.gap

                CentreButton {
                    id: logOut
                    objectName: "logOutButton"

                    width: powerSheet.share
                    height: powerSheet.circle + 36
                    stacked: true
                    raised: false
                    circleSize: powerSheet.circle
                    drawing: "logOut"
                    title: qsTr("Log Out…")
                    enabled: panel.canLogOut
                    onClicked: panel.logOutRequested()
                }
                CentreButton {
                    id: restart
                    objectName: "restartButton"

                    width: powerSheet.share
                    height: logOut.height
                    stacked: true
                    raised: false
                    circleSize: powerSheet.circle
                    drawing: "restart"
                    title: qsTr("Restart…")
                    enabled: panel.canReboot
                    onClicked: panel.restartRequested()
                }
                CentreButton {
                    id: shutDown
                    objectName: "shutDownButton"

                    width: powerSheet.share
                    height: logOut.height
                    stacked: true
                    raised: false
                    red: true
                    circleSize: powerSheet.circle
                    drawing: "power"
                    title: qsTr("Shut Down…")
                    enabled: panel.canPowerOff
                    onClicked: panel.shutDownRequested()
                }
            }
        }
    }

    Component {
        id: screensPage

        CentrePage {
            function focusFirst() {
                choices.forceActiveFocus();
            }

            title: qsTr("Screens")
            implicitHeight: room.y + choices.implicitHeight

            ScreensChoices {
                id: choices
                objectName: "screensChoices"

                anchors.fill: parent
                gap: panel.gap
                arrangements: panel.arrangements
                screens: panel.screenShapes
                onChosen: value => panel.arrangementChosen(value)
            }
        }
    }

    Component {
        id: soundPage

        CentrePage {
            id: soundSheet

            readonly property bool beside: panel.form === "wide"

            // At the one in use, which also brings it into view.
            function focusFirst() {
                (outputList.currentRow() ?? inputList.currentRow() ?? soundSheet).forceActiveFocus();
            }

            title: qsTr("Sound")
            implicitHeight: room.y + lists.height

            Flickable {
                id: scroller
                objectName: "soundScroller"

                // What the keyboard goes to scrolls into view.
                readonly property Item keyboardItem: Window.activeFocusItem

                function show() {
                    for (let item = keyboardItem; item !== null; item = item.parent) {
                        if (item !== lists)
                            continue;
                        const at = keyboardItem.mapToItem(lists, 0, 0).y;
                        contentY = Math.max(0, at + keyboardItem.height - height, Math.min(contentY, at));
                    }
                }

                onKeyboardItemChanged: show()
                // Also once the card has its height and the rows theirs.
                onHeightChanged: show()
                onContentHeightChanged: show()

                anchors.fill: parent
                contentHeight: lists.height
                boundsBehavior: Flickable.StopAtBounds
                interactive: contentHeight > height
                clip: true

                Item {
                    id: lists

                    width: scroller.width
                    height: soundSheet.beside ? Math.max(outputs.height, inputs.y + inputs.height)
                                              : inputs.y + inputs.height

                    Devices {
                        id: outputs

                        width: soundSheet.beside ? (lists.width - panel.gap) / 2 : lists.width
                        heading: qsTr("Output")

                        SoundList {
                            id: outputList
                            objectName: "outputList"

                            width: parent.width
                            kind: "output"
                            devices: panel.outputs
                            noneText: qsTr("No Speakers or Headphones")
                            onChosen: device => panel.outputChosen(device)
                        }
                    }
                    Devices {
                        id: inputs

                        x: soundSheet.beside ? outputs.width + panel.gap : 0
                        y: soundSheet.beside ? 0 : outputs.height + Theme.space.xs
                        width: outputs.width
                        heading: qsTr("Microphone")

                        SoundList {
                            id: inputList
                            objectName: "inputList"

                            width: parent.width
                            kind: "input"
                            devices: panel.inputs
                            noneText: qsTr("No Microphone")
                            onChosen: device => panel.inputChosen(device)
                        }
                    }
                }
            }
        }
    }

    // A list of devices on its surface, under its heading.
    component Devices: Item {
        id: group

        property string heading: ""
        default property alias content: inside.data

        height: surface.y + surface.height

        Label {
            id: headingLabel

            x: Theme.space.xs
            width: parent.width - 2 * x
            height: implicitHeight + Theme.space.xxs
            textStyle: Theme.type.footnote
            emphasized: true
            color: Theme.color.secondaryLabel
            elide: Text.ElideRight
            text: group.heading
        }
        CentreSurface {
            id: surface

            y: headingLabel.height
            width: parent.width
            height: inside.height + 2 * Theme.space.xxs

            Item {
                id: inside

                x: Theme.space.xxs
                y: Theme.space.xxs
                width: parent.width - 2 * x
                height: childrenRect.height
            }
        }
    }
}
