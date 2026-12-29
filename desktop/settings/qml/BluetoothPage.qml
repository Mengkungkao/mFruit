// Bluetooth: turn it on and off, connect and disconnect the devices paired
// with this computer, forget them, and pair a device nearby.
//
// It is all BlueZ's (Bluetooth). BlueZ looks for devices while this page
// shows, but with a speaker connected only after a tap and a question: a
// search breaks up its sound. When a device needs a code to pair, a sheet
// shows it, compares it or asks for it; leaving the sheet or the page cancels
// the pairing.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

DetailPage {
    id: page

    required property Bluetooth bluetooth
    readonly property bool usable: bluetooth.available && bluetooth.hasAdapter
    // The row or button to give the keyboard back to when a sheet or alert
    // closes.
    property Item lastItem: null
    // For tests.
    readonly property alias codeSheet: codeSheet
    readonly property alias pinSheet: pinSheet
    readonly property alias deviceSheet: deviceSheet
    readonly property alias forgetAlert: forgetAlert
    readonly property alias messageAlert: messageAlert
    readonly property alias searchAlert: searchAlert

    function giveBackFocus() {
        if (deviceSheet.opened)
            deviceSheet.forceActiveFocus();
        else if (lastItem !== null)
            lastItem.forceActiveFocus();
        else
            page.forceActiveFocus();
    }

    function pair(row, path) {
        lastItem = row;
        bluetooth.pair(path);
    }

    // A tap on a paired device: connects it, or shows its details once it is.
    function choose(row, path) {
        if (bluetooth.device(path).connected)
            openDetails(row, path);
        else {
            lastItem = row;
            bluetooth.connectDevice(path);
        }
    }

    function openDetails(item, path) {
        lastItem = item;
        deviceSheet.path = path;
        deviceSheet.info = bluetooth.device(path);
        deviceSheet.open();
    }

    // A tap on Search for Devices: not without knowing what it does to the
    // sound. Under way, it neither asks again nor starts anew.
    function askToSearch(row) {
        if (bluetooth.discovering)
            return;
        lastItem = row;
        searchAlert.open();
    }

    function tell(title, text) {
        messageAlert.title = title;
        messageAlert.message = text;
        messageAlert.open();
    }

    Connections {
        target: page.bluetooth

        function onChanged() {
            // The speaker went: the page looks for devices by itself.
            if (searchAlert.opened && !page.bluetooth.searchDisturbs) {
                searchAlert.close();
                page.lastItem = null;
                page.giveBackFocus();
            }
            if (!deviceSheet.opened)
                return;
            const info = page.bluetooth.device(deviceSheet.path);
            if (info.name !== undefined) {
                deviceSheet.info = info;
                return;
            }
            // Forgotten, here or elsewhere.
            forgetAlert.close();
            deviceSheet.close();
            page.giveBackFocus();
        }
        function onCodeShown(name: string, code: string, typed: int) {
            codeSheet.show(name, code, typed, false);
        }
        function onCodeToCompare(name: string, code: string) {
            codeSheet.show(name, code, 0, true);
        }
        function onPinNeeded(name: string, number: bool) {
            pinSheet.name = name;
            pinSheet.number = number;
            pinField.clear();
            pinSheet.open();
            pinField.forceActiveFocus();
        }
        function onQuestionOver() {
            if (!codeSheet.opened && !pinSheet.opened)
                return;
            codeSheet.close();
            pinSheet.close();
            pinField.clear();
            page.giveBackFocus();
        }
        function onFailed(name: string, what: string, message: string) {
            page.tell(what === "pair" ? "Pairing Unsuccessful"
                    : what === "connect" ? "Connection Unsuccessful" : "Bluetooth", message);
        }
    }

    GroupedList {
        objectName: "bluetoothList"

        width: parent.width
        footer: !page.bluetooth.available
                ? "The Bluetooth service is not running, so Settings cannot reach the Bluetooth."
              : !page.bluetooth.hasAdapter ? "This computer has no Bluetooth."
              : ""

        ListRow {
            objectName: "item-bluetooth"

            text: "Bluetooth"
            accessory: ListRow.Toggle
            enabled: page.usable
            // The keyboard starts here: Space turns Bluetooth off and on.
            focus: true
            onToggled: page.bluetooth.setPowered(checked)

            // BlueZ's word, after a tap as well.
            Binding on checked {
                value: page.bluetooth.powered
            }
        }
    }

    // The devices paired with this computer.
    GroupedList {
        objectName: "item-devices"

        width: parent.width
        visible: page.usable && page.bluetooth.powered && page.bluetooth.devices.count > 0
        header: "My Devices"

        Repeater {
            model: page.bluetooth.devices

            DeviceRow {
                id: deviceRow

                required property var model

                objectName: "device-" + model.name
                text: model.name
                value: model.status
                busy: model.busy
                hasInfo: true
                onClicked: page.choose(deviceRow, deviceRow.model.path)
                onInfoClicked: page.openDetails(deviceRow.infoButton, deviceRow.model.path)
                Keys.onReturnPressed: page.choose(deviceRow, deviceRow.model.path)
                Keys.onEnterPressed: page.choose(deviceRow, deviceRow.model.path)
            }
        }
    }

    // The others in range.
    Item {
        objectName: "item-nearby"

        width: parent.width
        height: nearbyList.height
        visible: page.usable && page.bluetooth.powered

        GroupedList {
            id: nearbyList
            objectName: "nearbyList"

            width: parent.width
            header: "Nearby Devices"
            footer: page.bluetooth.searchDisturbs
                    ? "To pair a keyboard, mouse, speaker or headphones, put it in pairing mode and search. "
                      + "The sound of the speaker or headphones connected now breaks up during a search."
                    : "To pair a keyboard, mouse, speaker or headphones, put it in pairing mode. Then choose it here."

            Repeater {
                model: page.bluetooth.nearby

                DeviceRow {
                    id: nearbyRow

                    required property var model

                    objectName: "nearby-" + model.name
                    text: model.name
                    value: model.busy ? model.status : ""
                    busy: model.busy
                    onClicked: page.pair(nearbyRow, nearbyRow.model.path)
                    Keys.onReturnPressed: page.pair(nearbyRow, nearbyRow.model.path)
                    Keys.onEnterPressed: page.pair(nearbyRow, nearbyRow.model.path)
                }
            }
            ListRow {
                objectName: "noneNearby"

                visible: page.bluetooth.nearby.count === 0 && !page.bluetooth.searchDisturbs
                text: "Looking for devices\u2026"
                focusPolicy: Qt.NoFocus
                hoverEnabled: false
            }
            ListRow {
                id: searchRow
                objectName: "searchButton"

                visible: page.bluetooth.searchDisturbs
                text: page.bluetooth.discovering ? "Searching\u2026" : "Search for Devices"
                onClicked: page.askToSearch(searchRow)
                Keys.onReturnPressed: page.askToSearch(searchRow)
                Keys.onEnterPressed: page.askToSearch(searchRow)
            }
        }

        ActivityIndicator {
            objectName: "searching"

            anchors.right: parent.right
            anchors.rightMargin: Theme.space.md
            y: 1
            size: 14
            visible: page.bluetooth.discovering
            running: page.bluetooth.discovering
        }
    }

    overlay: [
        // A device's details.
        Sheet {
            id: deviceSheet
            objectName: "deviceSheet"

            property string path: ""
            // Bluetooth.device()'s; what it last was once the device is gone.
            property var info: ({})
            readonly property bool connected: info.connected ?? false
            readonly property int battery: info.battery ?? -1

            title: info.name ?? ""
            doneText: "Done"
            detent: 0.6
            onAccepted: page.giveBackFocus()
            onRejected: page.giveBackFocus()

            Column {
                x: Theme.space.margin
                y: Theme.space.lg
                width: parent.width - 2 * Theme.space.margin
                spacing: Theme.space.xl

                GroupedList {
                    width: parent.width

                    ListRow {
                        objectName: "deviceStatus"

                        text: "Status"
                        value: (deviceSheet.info.busy ?? false) ? deviceSheet.info.status
                             : deviceSheet.connected ? "Connected" : "Not Connected"
                        focusPolicy: Qt.NoFocus
                        hoverEnabled: false
                    }
                    ListRow {
                        objectName: "deviceBattery"

                        visible: deviceSheet.connected && deviceSheet.battery >= 0
                        text: "Battery"
                        value: deviceSheet.battery + "%"
                        focusPolicy: Qt.NoFocus
                        hoverEnabled: false
                    }
                }
                GroupedList {
                    width: parent.width
                    footer: "A forgotten device no longer connects by itself. To use it again, pair it again."

                    ListRow {
                        id: connectRow
                        objectName: "deviceConnect"

                        function choose() {
                            if (deviceSheet.connected)
                                page.bluetooth.disconnectDevice(deviceSheet.path);
                            else
                                page.bluetooth.connectDevice(deviceSheet.path);
                        }

                        text: deviceSheet.connected ? "Disconnect" : "Connect"
                        enabled: !(deviceSheet.info.busy ?? false)
                        onClicked: choose()
                        Keys.onReturnPressed: choose()
                        Keys.onEnterPressed: choose()
                    }
                    ListRow {
                        objectName: "deviceForget"

                        text: "Forget This Device\u2026"
                        onClicked: forgetAlert.open()
                        Keys.onReturnPressed: forgetAlert.open()
                        Keys.onEnterPressed: forgetAlert.open()
                    }
                }
            }
        },

        // A code to type on the device, or to compare with the one it shows.
        Sheet {
            id: codeSheet
            objectName: "codeSheet"

            property string name: ""
            property string code: ""
            // How many of its keys have been typed on the device.
            property int typed: 0
            property bool compare: false

            function show(name, code, typed, compare) {
                codeSheet.name = name;
                codeSheet.code = code;
                codeSheet.typed = typed;
                codeSheet.compare = compare;
                if (!opened)
                    open();
            }

            title: "Pair Device"
            cancelText: "Cancel"
            doneText: compare ? "Pair" : ""
            detent: 0.5
            onAccepted: page.bluetooth.answerCode()
            onRejected: {
                page.bluetooth.cancelPairing();
                page.giveBackFocus();
            }
            Keys.onReturnPressed: if (compare) accept()
            Keys.onEnterPressed: if (compare) accept()

            Column {
                x: Theme.space.margin
                y: Theme.space.lg
                width: parent.width - 2 * Theme.space.margin
                spacing: Theme.space.xl

                Label {
                    objectName: "codeText"
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    textStyle: Theme.type.body
                    text: codeSheet.compare
                          ? "Does \u201c" + codeSheet.name + "\u201d show this code?"
                          : "Type this code on \u201c" + codeSheet.name + "\u201d, then press Return or Enter there."
                }
                Row {
                    objectName: "code"
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: Theme.space.xs

                    // Read out digit by digit.
                    Accessible.role: Accessible.StaticText
                    Accessible.name: codeSheet.code.split("").join(" ")

                    Repeater {
                        model: codeSheet.code.split("")

                        Label {
                            required property string modelData
                            required property int index

                            objectName: "digit" + index
                            width: 28
                            horizontalAlignment: Text.AlignHCenter
                            textStyle: Theme.type.largeTitle
                            emphasized: true
                            color: index < codeSheet.typed ? Theme.color.accent : Theme.color.label
                            text: modelData
                            Accessible.ignored: true
                        }
                    }
                }
            }
        },

        // The PIN of an old device, or the code a device shows.
        Sheet {
            id: pinSheet
            objectName: "pinSheet"

            property string name: ""
            property bool number: false
            readonly property string problem: page.bluetooth.pinProblem(pinField.text, number)

            title: "Pair Device"
            cancelText: "Cancel"
            doneText: "Pair"
            doneEnabled: problem === ""
            detent: 0.5
            onAccepted: {
                page.bluetooth.answerPin(pinField.text);
                pinField.clear();
            }
            onRejected: {
                pinField.clear();
                page.bluetooth.cancelPairing();
                page.giveBackFocus();
            }

            Column {
                x: Theme.space.margin
                y: Theme.space.lg
                width: parent.width - 2 * Theme.space.margin
                spacing: Theme.space.sm

                Label {
                    objectName: "pinText"
                    width: parent.width
                    wrapMode: Text.Wrap
                    textStyle: Theme.type.body
                    text: pinSheet.number
                          ? "Enter the code that \u201c" + pinSheet.name + "\u201d shows."
                          : "Enter the PIN of \u201c" + pinSheet.name + "\u201d. It is often in its manual; "
                            + "many use 0000 or 1234."
                }
                EntryField {
                    id: pinField
                    objectName: "pinField"

                    width: parent.width
                    placeholderText: pinSheet.number ? "Code" : "PIN"
                    onAccepted: pinSheet.accept()
                }
                Label {
                    objectName: "pinProblem"
                    width: parent.width
                    wrapMode: Text.Wrap
                    textStyle: Theme.type.footnote
                    color: Theme.color.secondaryLabel
                    visible: pinField.text !== "" && pinSheet.problem !== ""
                    text: pinSheet.problem
                }
            }
        },

        Alert {
            id: forgetAlert
            objectName: "forgetAlert"

            title: "Forget \u201c" + (deviceSheet.info.name ?? "") + "\u201d?"
            message: "This computer will no longer connect to it."
            buttons: [{ text: "Cancel", role: "cancel" }, { text: "Forget", role: "destructive" }]
            onClicked: index => {
                if (index === 1)
                    page.bluetooth.forget(deviceSheet.path);
                page.giveBackFocus();
            }
        },

        Alert {
            id: searchAlert
            objectName: "searchAlert"

            title: "Search for devices?"
            message: "The sound on " + (page.bluetooth.searchDisturbsWhat || "your speaker or headphones")
                     + " will break up for about 10 seconds."
            buttons: [{ text: "Cancel", role: "cancel" }, { text: "Search", role: "default" }]
            onClicked: index => {
                if (index === 1)
                    page.bluetooth.search();
                page.giveBackFocus();
            }
        },

        Alert {
            id: messageAlert
            objectName: "messageAlert"

            buttons: [{ text: "OK", role: "default" }]
            onClicked: page.giveBackFocus()
            Keys.onEscapePressed: choose(0)
        }
    ]
}
