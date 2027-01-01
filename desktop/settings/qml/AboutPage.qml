// About: what computer this is, the name others on the network find it by,
// the system on it, and whether power or heat slows it down. The name is the
// computer's own setting, so mfruitos-system changes it (SystemSettings), as
// an administrator may; it waits for a restart, which the bar at the bottom
// offers (DetailPage). What cannot be read says so.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

DetailPage {
    id: page

    // Somebody can see the window.
    property bool seen: true
    readonly property alias system: systemSettings
    readonly property alias computer: computerInfo
    // For tests.
    readonly property alias nameSheet: nameSheet
    readonly property alias messageAlert: messageAlert

    readonly property bool canRename: system.available && system.values.hostname !== undefined
    // The one it has now, when there is no other to show.
    readonly property string name: system.values.hostname ?? computer.hostName

    function orNot(text) {
        return text === "" ? "Not Available" : text;
    }

    // Looks at the temperature and the firmware's flags again.
    function look() {
        computer.refresh();
        system.readThrottled();
    }

    restartSystem: systemSettings

    SystemSettings {
        id: systemSettings
    }

    ComputerInfo {
        id: computerInfo
    }

    Timer {
        interval: 3000
        running: page.seen
        repeat: true
        triggeredOnStart: true
        onTriggered: page.look()
    }

    Connections {
        target: page.system

        function onFailed(name: string, message: string) {
            messageAlert.title = name === "restart" ? "Could not restart" : "Could not change the name";
            messageAlert.message = message;
            messageAlert.open();
        }
    }

    GroupedList {
        objectName: "computerGroup"

        width: parent.width
        footer: page.system.missing ? "mFruit OS\u2019s system service is not installed, so the name cannot be changed "
                                      + "here."
                                    : ""

        ListRow {
            id: nameRow
            objectName: "item-name"

            text: "Name"
            value: page.name
            enabled: page.canRename && !page.system.busy.includes("hostname")
            accessory: ListRow.Chevron
            // The keyboard starts here.
            focus: true
            onClicked: {
                page.lastSetting = nameRow;
                nameField.text = page.name;
                nameSheet.open();
                nameField.forceActiveFocus();
                nameField.selectAll();
            }
            Keys.onReturnPressed: click()
        }
        InfoRow {
            objectName: "item-model"

            text: "Model"
            value: page.orNot(page.computer.model)
        }
        InfoRow {
            objectName: "item-memory"

            text: "Memory"
            value: page.orNot(page.computer.memory)
        }
    }

    GroupedList {
        width: parent.width

        InfoRow {
            objectName: "item-version"

            text: "mFruit OS Version"
            value: page.orNot(page.computer.version)
        }
        InfoRow {
            objectName: "item-kernel"

            text: "Kernel"
            value: page.computer.kernel
        }
    }

    GroupedList {
        objectName: "healthGroup"

        width: parent.width
        footer: page.computer.throttlingAdvice(page.system.throttled)

        InfoRow {
            objectName: "item-temperature"

            text: "Temperature"
            value: page.orNot(page.computer.temperature)
        }
        InfoRow {
            objectName: "item-throttling"

            text: "Throttling"
            value: page.computer.throttlingText(page.system.throttled)
        }
    }

    overlay: [
        Sheet {
            id: nameSheet
            objectName: "nameSheet"

            readonly property string problem: page.computer.nameProblem(nameField.text)

            title: "Name"
            cancelText: "Cancel"
            doneText: "Save"
            doneEnabled: problem === "" && nameField.text !== page.name
            detent: 0.5
            onAccepted: {
                page.giveBackKeyboard();
                page.system.set("hostname", nameField.text);
            }
            onRejected: page.giveBackKeyboard()

            Column {
                x: Theme.space.margin
                y: Theme.space.lg
                width: parent.width - 2 * Theme.space.margin
                spacing: Theme.space.sm

                Label {
                    width: parent.width
                    wrapMode: Text.Wrap
                    textStyle: Theme.type.body
                    text: "Other computers on the network find this one by its name."
                }
                EntryField {
                    id: nameField
                    objectName: "nameField"

                    width: parent.width
                    placeholderText: "Name"
                    maximumLength: 63
                    onAccepted: nameSheet.accept()
                }
                Label {
                    objectName: "nameProblem"
                    width: parent.width
                    wrapMode: Text.Wrap
                    textStyle: Theme.type.footnote
                    color: Theme.color.secondaryLabel
                    visible: nameField.text !== "" && nameSheet.problem !== ""
                    text: nameSheet.problem
                }
            }
        },
        Alert {
            id: messageAlert

            buttons: [{ text: "OK", role: "default" }]
            onClicked: page.giveBackKeyboard()
        }
    ]
}
