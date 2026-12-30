// Control Centre's tiles, laid out as on the Gallery's Control Centre page:
// Wi-Fi and Bluetooth wide on the left, the moon (Dark Mode) and the bell
// (Do Not Disturb) beside them, then levels as tall as both rows: the
// screen's brightness, only when it has a backlight, and the volume, whose
// speaker mutes. With several screens connected, how they work together is
// under those (ScreensTile). Then the output and the microphone in use; a tap
// on one opens the list to choose from, right below. Lock, Rest, which turns the
// screen off, and Log Out, Restart and Shut Down are under all of it. It shows the values it is given and asks for
// changes through its signals; ControlCentre.qml connects them to the
// shell's sources, the tests to their own.
//
// Tab goes through Wi-Fi, Bluetooth, Dark Mode, Do Not Disturb, the levels,
// the screens, the output, the microphone, the list that is open and the power buttons;
// Space flips a switch or mutes, the arrow keys move a level, and Space or
// Enter opens a list, chooses from it, or presses a power button.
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
    // A sound server answers; the outputs and microphones it has (as
    // SoundDevices has them) and the names of the ones in use, or "".
    property bool soundAvailable: true
    property var outputs: null
    property var inputs: null
    property string outputName: ""
    property string inputName: ""
    // The screen has a backlight, and how bright it is, from 0 to 1.
    property bool brightnessAvailable: false
    property real brightness: 0
    // How several screens work together (Displays.arrangements); empty with
    // one.
    property var arrangements: []
    // The screens can turn off.
    property bool canLock: false
    property bool canRest: false
    property bool canLogOut: true
    property bool canReboot: true
    property bool canPowerOff: true
    // The blurred wallpaper, and where the panel is on the screen.
    property Item backdrop: null
    property point origin: Qt.point(0, 0)

    readonly property int unit: 72
    readonly property int gap: Theme.space.sm
    // How tall it may be: a long list scrolls.
    property real maxHeight: Infinity
    // The list that is open: "output", "input" or "".
    property string soundOpen: ""
    // Nothing moves.
    readonly property bool settled: !soundMoves.running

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

    function focusFirst() {
        wifi.forceActiveFocus();
    }

    // The keyboard at how the screens work together, if there are several.
    function focusScreens() {
        (screens.visible ? screens : wifi).forceActiveFocus();
    }

    // Closes the list that is open, with the keyboard on its tile; false if
    // there is none.
    function closeList(): bool {
        if (soundOpen === "")
            return false;
        (soundOpen === "output" ? outputTile : inputTile).forceActiveFocus();
        soundOpen = "";
        return true;
    }

    // As it is when it opens: no list, and nothing moving.
    function reset() {
        soundOpen = "";
        soundMoves.stop();
        soundList.room = 0;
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
        KeyNavigation.tab: screens.visible ? screens : outputTile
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

    ScreensTile {
        id: screens
        objectName: "screensTile"

        y: 2 * (panel.unit + panel.gap)
        width: panel.implicitWidth
        height: implicitHeight
        visible: panel.arrangements.length > 0
        arrangements: panel.arrangements
        backdrop: panel.backdrop
        backdropOffset: panel.at(screens)
        KeyNavigation.tab: outputTile
        onChosen: value => panel.arrangementChosen(value)
    }

    // The output and the microphone: a tap opens the list, or closes it.
    SoundTile {
        id: outputTile
        objectName: "outputTile"

        y: screens.visible ? screens.y + screens.height + panel.gap : screens.y
        width: (panel.implicitWidth - panel.gap) / 2
        height: panel.unit
        title: qsTr("Output")
        name: !panel.soundAvailable ? qsTr("Unavailable") : panel.outputName !== "" ? panel.outputName : qsTr("None")
        open: panel.soundOpen === "output"
        backdrop: panel.backdrop
        backdropOffset: panel.at(outputTile)
        onClicked: panel.soundOpen = open ? "" : "output"

        Glyph {
            anchors.centerIn: parent
            name: "speaker"
            size: 18
        }
    }
    SoundTile {
        id: inputTile
        objectName: "inputTile"

        x: outputTile.width + panel.gap
        y: outputTile.y
        width: outputTile.width
        height: panel.unit
        title: qsTr("Microphone")
        name: !panel.soundAvailable ? qsTr("Unavailable") : panel.inputName !== "" ? panel.inputName : qsTr("None")
        open: panel.soundOpen === "input"
        backdrop: panel.backdrop
        backdropOffset: panel.at(inputTile)
        onClicked: panel.soundOpen = open ? "" : "input"

        MicrophoneGlyph {
            anchors.centerIn: parent
            size: 18
        }
    }

    // The list, under both tiles. A focus scope, which keeps the keyboard in
    // the panel when the device it is on goes.
    FocusScope {
        id: soundList
        objectName: "soundList"

        // The list shown, also while it closes.
        property string kind: "output"
        // How far the power buttons make way for it, and how far they will.
        property real room: 0
        // From the tap on its tile until it is all there.
        property bool opening: false
        readonly property real wantedRoom: {
            if (panel.soundOpen === "")
                return 0;
            const others = y + power.height + panel.gap;
            return Math.min(choices.implicitHeight + 2 * Theme.space.xxs, Math.max(88, panel.maxHeight - others))
                   + panel.gap;
        }

        y: outputTile.y + panel.unit + panel.gap
        width: panel.implicitWidth
        height: Math.max(0, room - panel.gap)
        // From the first moment, so that Tab goes into it at once.
        visible: panel.soundOpen !== "" || height > 0
        // Fades with the first of the way.
        opacity: Math.min(1, height / 88)

        // Puts the one in use in view, for the height the list will have.
        function showCurrent() {
            const row = (kind === "output" ? outputList : inputList).currentRow();
            const seen = wantedRoom - panel.gap - 2 * Theme.space.xxs;
            const middle = row === null ? 0 : row.y + (row.height - seen) / 2;
            scroller.contentY = Math.max(0, Math.min(middle, choices.implicitHeight - seen));
        }

        onWantedRoomChanged: {
            soundMoves.to = wantedRoom;
            soundMoves.restart();
            if (opening)
                showCurrent();
        }

        Connections {
            target: panel

            function onSoundOpenChanged() {
                if (panel.soundOpen === "")
                    return;
                soundList.kind = panel.soundOpen;
                soundList.opening = true;
                soundList.showCurrent();
                // Also when both lists are as tall, and nothing moves.
                soundMoves.restart();
            }
        }
        NumberAnimation {
            id: soundMoves

            target: soundList
            property: "room"
            duration: Theme.motion.medium
            easing.type: Theme.motion.easeOut
            onFinished: soundList.opening = false
        }

        MaterialRect {
            anchors.fill: parent
            radius: Theme.radius.panel
            material: Theme.material.regular
            backdrop: panel.backdrop
            backdropOffset: panel.at(soundList)
        }
        // Taps between the rows stay here.
        MouseArea {
            anchors.fill: parent
        }
        Flickable {
            id: scroller

            // What the keyboard goes to scrolls into view.
            readonly property Item keyboardItem: Window.activeFocusItem

            onKeyboardItemChanged: {
                for (let item = keyboardItem; item !== null; item = item.parent) {
                    if (item !== choices)
                        continue;
                    const top = keyboardItem.mapToItem(choices, 0, 0).y;
                    contentY = Math.max(0, top + keyboardItem.height - height, Math.min(contentY, top));
                }
            }

            anchors.fill: parent
            anchors.margins: Theme.space.xxs
            contentHeight: choices.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height
            clip: true

            Column {
                id: choices

                width: scroller.width
                // The rows are in their places a moment after the tap.
                onImplicitHeightChanged: if (soundList.opening)
                    soundList.showCurrent()

                SoundList {
                    id: outputList
                    objectName: "outputList"

                    width: parent.width
                    visible: soundList.kind === "output"
                    kind: "output"
                    devices: panel.outputs
                    noneText: qsTr("No Speakers or Headphones")
                    onChosen: device => panel.outputChosen(device)
                }
                SoundList {
                    id: inputList
                    objectName: "inputList"

                    width: parent.width
                    visible: soundList.kind === "input"
                    kind: "input"
                    devices: panel.inputs
                    noneText: qsTr("No Microphone")
                    onChosen: device => panel.inputChosen(device)
                }
            }
        }
    }

    // Lock and Rest, and under them Log Out, Restart and Shut Down, which ask first:
    // words, on a strip of their own.
    MaterialRect {
        id: power

        y: soundList.y + soundList.room
        width: panel.implicitWidth
        height: restRow.visible ? 2 * 52 : 52
        radius: Theme.radius.panel
        material: Theme.material.regular
        backdrop: panel.backdrop
        backdropOffset: panel.at(power)

        Row {
            id: restRow

            // Side by side, or the one there is.
            readonly property real share: power.width / (panel.canLock && panel.canRest ? 2 : 1)

            visible: panel.canLock || panel.canRest

            // No KeyNavigation, which stops at a button that is not there when
            // going backwards: the order that they are in does it.
            PowerButton {
                id: lock
                objectName: "lockButton"

                visible: panel.canLock
                width: restRow.share
                text: qsTr("Lock")
                onClicked: panel.lockRequested()
            }
            PowerButton {
                id: rest
                objectName: "restButton"

                visible: panel.canRest
                width: restRow.share
                text: qsTr("Rest")
                onClicked: panel.restRequested()
            }
        }
        Row {
            y: power.height - height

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
        height: 52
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
