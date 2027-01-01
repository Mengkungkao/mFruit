// Wi-Fi: turn it on and off, join a network in range or one that does not
// show its name, see the details of the one joined and whether it is joined
// by itself, forget the networks joined before, and set the country whose
// rules the radio follows.
//
// Wi-Fi itself is NetworkManager's (Wifi); the country is a setting of the
// computer, changed through mfruitos-system (SystemSettings), which calls
// raspi-config. Both ask polkit, so an administrator at the screen may and
// anyone else is told only an administrator can.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import "typing.js" as Typing

DetailPage {
    id: page

    required property Wifi wifi
    readonly property alias system: system
    readonly property alias countries: countries
    // The Wi-Fi country, a two-letter code, or "" when none is set.
    readonly property string country: system.values.wifiCountry ?? ""
    readonly property bool usable: wifi.available && wifi.hasDevice
    // The row to give the keyboard back to when a sheet or alert closes.
    property Item lastRow: null
    // For tests.
    readonly property alias networkSheet: networkSheet
    readonly property alias passwordSheet: passwordSheet
    readonly property alias hiddenSheet: hiddenSheet
    readonly property alias countrySheet: countrySheet
    readonly property alias forgetAlert: forgetAlert
    readonly property alias messageAlert: messageAlert

    function giveBackFocus() {
        // An alert closed over the details: they are still there.
        if (networkSheet.opened)
            forgetRow.forceActiveFocus();
        else if (lastRow !== null && lastRow.visible)
            lastRow.forceActiveFocus();
        else if (lastRow !== null)
            wifiRow.forceActiveFocus();
        else
            page.forceActiveFocus();
    }

    // The details of the network joined.
    function openDetails(item) {
        lastRow = item;
        networkSheet.ssid = wifi.current;
        detailsView.contentY = 0;
        networkSheet.open();
        // The keyboard starts here: Space turns Auto-Join off and on.
        autoJoinRow.forceActiveFocus();
    }

    function join(row, ssid) {
        lastRow = row;
        wifi.join(ssid);
    }

    function askPassword(ssid, security, wrong) {
        passwordSheet.ssid = ssid;
        passwordSheet.security = security;
        passwordSheet.wrong = wrong;
        passwordField.clear();
        passwordSheet.open();
        passwordField.forceActiveFocus();
    }

    function openHidden(row) {
        lastRow = row;
        hiddenName.clear();
        hiddenPassword.clear();
        securityControl.currentIndex = 1;
        hiddenSheet.open();
        hiddenName.forceActiveFocus();
    }

    function askForget(row, ssid) {
        if (!networkSheet.opened)
            lastRow = row;
        forgetAlert.ssid = ssid;
        forgetAlert.open();
    }

    function openCountries(row) {
        lastRow = row;
        // Once the change asked for has been made.
        if (system.busy.includes("wifiCountry"))
            return;
        countrySearch.clear();
        countrySheet.used = true;
        countryView.currentIndex = countryView.indexOf(page.country);
        countryView.positionViewAtIndex(Math.max(0, countryView.currentIndex), ListView.Center);
        countrySheet.open();
        // Not the search field, which would bring up the on-screen keyboard.
        countryView.forceActiveFocus();
    }

    function tell(title, text) {
        messageAlert.title = title;
        messageAlert.message = text;
        messageAlert.open();
    }

    SystemSettings {
        id: system
    }

    CountryList {
        id: countries
    }

    Connections {
        target: page.wifi

        // The details are of the network joined: it was left, or forgotten,
        // here or elsewhere.
        function onChanged() {
            if (!networkSheet.opened || page.wifi.current === networkSheet.ssid)
                return;
            forgetAlert.close();
            networkSheet.close();
            page.giveBackFocus();
        }
        function onPasswordNeeded(ssid: string, security: string, wrong: bool) {
            page.askPassword(ssid, security, wrong);
        }
        function onFailed(ssid: string, message: string) {
            page.tell(ssid !== "" ? "Could not join \u201c" + ssid + "\u201d" : "Wi-Fi", message);
        }
    }

    Connections {
        target: system

        function onFailed(name: string, message: string) {
            if (name === "wifiCountry")
                page.tell("Could not change the Wi-Fi country", message);
        }
    }

    // Wi-Fi itself, and the network joined.
    GroupedList {
        width: parent.width
        footer: !page.wifi.available ? "NetworkManager is not running, so Settings cannot reach the Wi-Fi."
              : !page.wifi.hasDevice ? "This computer has no Wi-Fi."
              : !page.wifi.hardwareEnabled ? "A switch or rfkill keeps the Wi-Fi radio off."
              : ""

        ListRow {
            id: wifiRow
            objectName: "item-wifi"

            text: "Wi-Fi"
            accessory: ListRow.Toggle
            enabled: page.usable && page.wifi.hardwareEnabled
            // The keyboard starts here: Space turns Wi-Fi off and on.
            focus: true
            onToggled: page.wifi.setEnabled(checked)

            // NetworkManager's word, after a tap as well.
            Binding on checked {
                value: page.wifi.enabled
            }
        }
        NetworkRow {
            id: currentRow
            objectName: "currentNetwork"

            visible: page.wifi.enabled && page.wifi.current !== ""
            text: page.wifi.current
            joined: true
            secured: page.wifi.currentSecurity !== "open" && page.wifi.currentSecurity !== "owe"
            bars: page.wifi.barsFor(page.wifi.currentStrength)
            hasInfo: true
            onClicked: page.openDetails(currentRow)
            Keys.onReturnPressed: page.openDetails(currentRow)
            Keys.onEnterPressed: page.openDetails(currentRow)
            onInfoClicked: page.openDetails(currentRow.infoButton)
        }
        // A network that does not show its name, being joined: it is not
        // among the networks in range.
        NetworkRow {
            objectName: "joiningHidden"

            visible: page.wifi.enabled && page.wifi.joining !== "" && page.wifi.joining !== page.wifi.current
                     && page.wifi.securityOf(page.wifi.joining) === ""
            text: page.wifi.joining
            joining: true
            focusPolicy: Qt.NoFocus
            hoverEnabled: false
        }
    }

    // The networks in range, and one that does not show its name.
    Item {
        objectName: "item-networks"

        width: parent.width
        height: networkList.height
        visible: page.usable && page.wifi.enabled

        GroupedList {
            id: networkList

            width: parent.width
            header: "Networks"

            Repeater {
                model: page.wifi.networks

                NetworkRow {
                    id: networkRow

                    required property var model

                    objectName: "network-" + model.ssid
                    text: model.ssid
                    bars: model.bars
                    secured: model.secured
                    joining: model.joining
                    onClicked: page.join(networkRow, networkRow.model.ssid)
                    Keys.onReturnPressed: page.join(networkRow, networkRow.model.ssid)
                    Keys.onEnterPressed: page.join(networkRow, networkRow.model.ssid)
                }
            }
            ListRow {
                objectName: "searchingRow"

                visible: page.wifi.networks.count === 0
                text: page.wifi.scanning ? "Looking for networks\u2026"
                    : page.wifi.current !== "" ? "No other networks found" : "No networks found"
                focusPolicy: Qt.NoFocus
                hoverEnabled: false
            }
            ListRow {
                id: otherRow
                objectName: "otherNetwork"

                text: "Other\u2026"
                onClicked: page.openHidden(otherRow)
                Keys.onReturnPressed: page.openHidden(otherRow)
                Keys.onEnterPressed: page.openHidden(otherRow)
            }
        }

        ActivityIndicator {
            objectName: "scanning"

            anchors.right: parent.right
            anchors.rightMargin: Theme.space.md
            y: 1
            size: 14
            visible: page.wifi.scanning
            running: page.wifi.scanning
        }
    }

    // The networks joined before.
    GroupedList {
        objectName: "item-known"

        width: parent.width
        visible: page.wifi.known.length > 0
        header: "Known Networks"
        footer: "The computer joins these by itself when they are in range, unless Auto-Join is off. "
                + "Choose one to forget it."

        Repeater {
            model: page.wifi.known

            ListRow {
                id: knownRow

                required property string modelData

                objectName: "known-" + modelData
                text: modelData
                value: page.wifi.enabled && modelData === page.wifi.current ? "Joined" : ""
                onClicked: page.askForget(knownRow, knownRow.modelData)
                Keys.onReturnPressed: page.askForget(knownRow, knownRow.modelData)
                Keys.onEnterPressed: page.askForget(knownRow, knownRow.modelData)
            }
        }
    }

    // The country.
    GroupedList {
        width: parent.width
        footer: system.missing ? "mFruit OS\u2019s system service is not installed, so the Wi-Fi country cannot be "
                                 + "changed here."
              : "The country sets which channels the Wi-Fi radio may use and how strongly it may send. "
                + "A Raspberry Pi keeps its Wi-Fi off until a country is set."

        ListRow {
            id: countryRow
            objectName: "item-country"

            text: "Wi-Fi Country"
            value: system.busy.includes("wifiCountry") ? "Changing\u2026"
                 : page.country !== "" ? countries.name(page.country)
                 : system.available ? "Not Set" : ""
            accessory: ListRow.Chevron
            enabled: system.available
            onClicked: page.openCountries(countryRow)
            Keys.onReturnPressed: page.openCountries(countryRow)
            Keys.onEnterPressed: page.openCountries(countryRow)
        }
    }

    overlay: [
        // The details of the network joined.
        Sheet {
            id: networkSheet
            objectName: "networkSheet"

            property string ssid: ""

            title: ssid
            doneText: "Done"
            detent: 0.8
            onAccepted: page.giveBackFocus()
            onRejected: page.giveBackFocus()

            Flickable {
                id: detailsView

                // What the keyboard goes to scrolls into view, as on the page.
                readonly property Item keyboardItem: page.keyboardItem
                onKeyboardItemChanged: {
                    // qmllint disable missing-property
                    if (!networkSheet.opened || keyboardItem?.visualFocus !== true)
                        return;
                    // qmllint enable missing-property
                    const top = keyboardItem.mapToItem(contentItem, 0, 0).y - Theme.space.lg;
                    const bottom = top + keyboardItem.height + 2 * Theme.space.lg;
                    contentY = Math.max(0, Math.min(Math.max(contentY, bottom - height), top));
                }

                anchors.fill: parent
                contentHeight: details.height + 2 * Theme.space.lg
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                Column {
                    id: details

                    x: Theme.space.margin
                    y: Theme.space.lg
                    width: parent.width - 2 * Theme.space.margin
                    spacing: Theme.space.xl

                    GroupedList {
                        width: parent.width
                        footer: "With Auto-Join on, the computer joins this network by itself when it is in range."

                        ListRow {
                            id: autoJoinRow
                            objectName: "networkAutoJoin"

                            text: "Auto-Join"
                            accessory: ListRow.Toggle
                            onToggled: page.wifi.setAutoJoin(checked)

                            // NetworkManager's word, after a tap as well.
                            Binding on checked {
                                value: page.wifi.autoJoin
                            }
                        }
                    }
                    GroupedList {
                        width: parent.width
                        header: "Details"

                        InfoRow {
                            objectName: "networkAddress"

                            visible: value !== ""
                            text: "IP Address"
                            value: page.wifi.address
                        }
                        InfoRow {
                            objectName: "networkRouter"

                            visible: value !== ""
                            text: "Router"
                            value: page.wifi.router
                        }
                        InfoRow {
                            objectName: "networkDns"

                            visible: value !== ""
                            text: "DNS"
                            value: page.wifi.dns
                        }
                        InfoRow {
                            objectName: "networkBand"

                            visible: value !== ""
                            text: "Band"
                            value: page.wifi.band
                        }
                        InfoRow {
                            objectName: "networkHardwareAddress"

                            visible: value !== ""
                            text: "Wi-Fi Address"
                            value: page.wifi.hardwareAddress
                        }
                    }
                    GroupedList {
                        width: parent.width

                        ListRow {
                            id: forgetRow
                            objectName: "networkForget"

                            text: "Forget This Network\u2026"
                            onClicked: page.askForget(forgetRow, networkSheet.ssid)
                            Keys.onReturnPressed: page.askForget(forgetRow, networkSheet.ssid)
                            Keys.onEnterPressed: page.askForget(forgetRow, networkSheet.ssid)
                        }
                    }
                }
            }
        },

        // The password of a network, asked for when it is joined.
        Sheet {
            id: passwordSheet
            objectName: "passwordSheet"

            property string ssid: ""
            property string security: ""
            // The last one given did not work.
            property bool wrong: false
            readonly property string problem: page.wifi.passwordProblem(security, passwordField.text)

            title: "Enter Password"
            cancelText: "Cancel"
            doneText: "Join"
            doneEnabled: problem === ""
            detent: passwordForm.detentFor(height, 0.5)
            onAccepted: {
                page.wifi.join(ssid, passwordField.text);
                passwordField.clear();
                page.giveBackFocus();
            }
            onRejected: {
                passwordField.clear();
                page.giveBackFocus();
            }

            FieldsForm {
                id: passwordForm

                Label {
                    objectName: "passwordPrompt"
                    width: parent.width
                    wrapMode: Text.Wrap
                    textStyle: Theme.type.body
                    text: passwordSheet.wrong
                          ? "The password for \u201c" + passwordSheet.ssid + "\u201d did not work. Try again."
                          : "Enter the password for \u201c" + passwordSheet.ssid + "\u201d."
                }
                EntryField {
                    id: passwordField
                    objectName: "passwordField"

                    width: parent.width
                    password: true
                    placeholderText: "Password"
                    onAccepted: passwordSheet.accept()
                }
                Label {
                    objectName: "passwordProblem"
                    width: parent.width
                    wrapMode: Text.Wrap
                    textStyle: Theme.type.footnote
                    color: Theme.color.secondaryLabel
                    visible: passwordField.text !== "" && passwordSheet.problem !== ""
                    text: passwordSheet.problem
                }
            }
        },

        // A network that does not show its name.
        Sheet {
            id: hiddenSheet
            objectName: "hiddenSheet"

            readonly property var securities: ["open", "psk", "sae"]
            readonly property string security: securities[securityControl.currentIndex]
            readonly property string problem: security === "open" ? ""
                                            : page.wifi.passwordProblem(security, hiddenPassword.text)

            title: "Other Network"
            cancelText: "Cancel"
            doneText: "Join"
            doneEnabled: hiddenName.text !== "" && problem === ""
            detent: hiddenForm.detentFor(height, 0.7)
            onAccepted: {
                page.wifi.joinHidden(hiddenName.text, security, security === "open" ? "" : hiddenPassword.text);
                hiddenPassword.clear();
                page.giveBackFocus();
            }
            onRejected: {
                hiddenPassword.clear();
                page.giveBackFocus();
            }

            FieldsForm {
                id: hiddenForm
                objectName: "hiddenForm"

                Label {
                    width: parent.width
                    wrapMode: Text.Wrap
                    textStyle: Theme.type.body
                    text: "Enter the name of a network that does not show it, and how it is secured."
                }
                EntryField {
                    id: hiddenName
                    objectName: "hiddenName"

                    width: parent.width
                    placeholderText: "Name"
                    // A network's name is at most 32 bytes.
                    maximumLength: 32
                    onAccepted: hiddenSheet.accept()
                }
                SegmentedControl {
                    id: securityControl
                    objectName: "hiddenSecurity"

                    width: parent.width
                    model: ["None", "WPA2", "WPA3"]
                    currentIndex: 1
                }
                EntryField {
                    id: hiddenPassword
                    objectName: "hiddenPassword"

                    width: parent.width
                    visible: hiddenSheet.security !== "open"
                    password: true
                    placeholderText: "Password"
                    onAccepted: hiddenSheet.accept()
                }
                Label {
                    width: parent.width
                    wrapMode: Text.Wrap
                    textStyle: Theme.type.footnote
                    color: Theme.color.secondaryLabel
                    visible: hiddenPassword.visible && hiddenPassword.text !== "" && hiddenSheet.problem !== ""
                    text: hiddenSheet.problem
                }
            }
        },

        // The countries, with a search field.
        Sheet {
            id: countrySheet
            objectName: "countrySheet"

            // Opened once: its rows are not made with the page, which would
            // take longer to show.
            property bool used: false

            function choose(code) {
                close();
                page.giveBackFocus();
                if (code !== page.country)
                    system.set("wifiCountry", code);
            }

            title: "Wi-Fi Country"
            cancelText: "Cancel"
            detent: 0.9
            onRejected: page.giveBackFocus()

            SearchField {
                id: countrySearch
                objectName: "countrySearch"

                x: Theme.space.margin
                y: Theme.space.sm
                width: parent.width - 2 * Theme.space.margin
                Keys.onDownPressed: {
                    countryView.currentIndex = 0;
                    countryView.forceActiveFocus();
                }
                onAccepted: {
                    if (countryView.count > 0)
                        countrySheet.choose(countryView.model[0].code);
                }
            }

            ListView {
                id: countryView
                objectName: "countryList"

                function indexOf(code) {
                    return model.findIndex(country => country.code === code);
                }

                anchors.top: countrySearch.bottom
                anchors.topMargin: Theme.space.sm
                anchors.bottom: parent.bottom
                width: parent.width
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: countrySheet.used ? countries.matching(countrySearch.text) : []
                keyNavigationEnabled: true
                Keys.onPressed: event => event.accepted = Typing.search(event, countrySearch)
                Keys.onUpPressed: event => {
                    if (currentIndex <= 0)
                        countrySearch.forceActiveFocus();
                    else
                        event.accepted = false;
                }

                delegate: ListRow {
                    id: countryItem

                    required property var modelData
                    required property int index

                    objectName: "country-" + modelData.code
                    width: ListView.view.width
                    text: modelData.name
                    accessory: ListRow.Checkmark
                    checked: modelData.code === page.country
                    focus: ListView.isCurrentItem
                    onClicked: countrySheet.choose(countryItem.modelData.code)
                    Keys.onReturnPressed: countrySheet.choose(countryItem.modelData.code)
                    Keys.onEnterPressed: countrySheet.choose(countryItem.modelData.code)
                }
            }
        },

        Alert {
            id: forgetAlert
            objectName: "forgetAlert"

            property string ssid: ""

            title: "Forget \u201c" + ssid + "\u201d?"
            message: "The computer will no longer join it by itself, and its password is removed."
            buttons: [{ text: "Cancel", role: "cancel" }, { text: "Forget", role: "destructive" }]
            onClicked: index => {
                if (index === 1)
                    page.wifi.forget(ssid);
                page.giveBackFocus();
            }
        },

        Alert {
            id: messageAlert
            objectName: "messageAlert"

            buttons: [{ text: "OK", role: "default" }]
            onClicked: page.giveBackFocus()
        }
    ]
}
