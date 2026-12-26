// Raspberry Pi: the interfaces of the GPIO header and the camera, remote
// access, and how the Pi starts. They are the computer's settings, so
// mfruitos-system changes them (SystemSettings), as an administrator may,
// with Raspberry Pi's own raspi-config. The interfaces wait for a restart:
// the bar at the bottom offers it (DetailPage).
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

DetailPage {
    id: page

    readonly property alias system: systemSettings
    // For tests.
    readonly property alias choiceSheet: choiceSheet
    readonly property alias messageAlert: messageAlert

    // What was asked for, by setting: shown until it is so, or refused.
    property var asked: ({})
    // The name others on the network find this computer by, or "" while a
    // new one waits for a restart.
    readonly property string address: system.values.hostname === undefined
                                      || system.restartNeeded.includes("hostname") ? ""
                                                                                    : system.values.hostname + ".local"

    readonly property var serialChoices: [
        { value: "off", text: "Off", detail: "Nothing uses the port." },
        { value: "port", text: "On", detail: "For a device or a program of yours." },
        { value: "console", text: "Login Console", detail: "A text login, over a cable from another computer." }
    ]
    readonly property var bootChoices: [
        { value: "desktop", text: "Desktop", detail: "The login screen, then the desktop." },
        { value: "console", text: "Console", detail: "A text login, without the desktop." }
    ]

    // A setting's value; undefined when it cannot be read.
    function value(name) {
        return system.busy.includes(name) ? asked[name] : system.values[name];
    }

    function change(name, to) {
        if (system.busy.includes(name))
            return;
        asked = Object.assign({}, asked, { [name]: to });
        system.set(name, to);
    }

    function textOf(choices, name) {
        return choices.find(choice => choice.value === value(name))?.text ?? "";
    }

    // Opened from its row, where the keyboard comes back to.
    function choose(row, name, title, choices) {
        if (system.busy.includes(name))
            return;
        lastSetting = row;
        choiceSheet.setting = name;
        choiceSheet.show(title, choices.map(choice => Object.assign({ current: choice.value === value(name) }, choice)));
    }

    restartSystem: systemSettings

    SystemSettings {
        id: systemSettings
    }

    Connections {
        target: page.system

        function onFailed(name: string, message: string) {
            const what = { i2c: "I2C", spi: "SPI", serial: "the serial port", camera: "the camera", ssh: "SSH",
                           vnc: "VNC", bootTo: "how the computer starts", autologin: "automatic login" };
            messageAlert.title = name === "restart" ? "Could not restart" : "Could not change " + (what[name] ?? name);
            messageAlert.message = message;
            messageAlert.open();
        }
    }

    // A switch for one of the computer's settings.
    component Switch: ListRow {
        id: row

        required property string setting

        accessory: ListRow.Toggle
        enabled: page.system.available && page.value(setting) !== undefined
        onToggled: page.change(setting, checked)

        // The service's word, after a tap as well.
        Binding on checked {
            value: page.value(row.setting) === true
        }
    }

    GroupedList {
        objectName: "interfacesGroup"

        width: parent.width
        header: "Interfaces"
        footer: page.system.missing ? "mFruit OS\u2019s system service is not installed, so these settings cannot be "
                                      + "changed here."
                                    : "Changes to the interfaces take effect when the computer restarts."

        Switch {
            objectName: "item-i2c"

            setting: "i2c"
            text: "I2C"
            subtitle: "Sensors and small displays on the GPIO header"
            // The keyboard starts here.
            focus: true
        }
        Switch {
            objectName: "item-spi"

            setting: "spi"
            text: "SPI"
            subtitle: "Displays, radios and converters on the GPIO header"
        }
        ListRow {
            id: serialRow
            objectName: "item-serial"

            text: "Serial Port"
            value: page.textOf(page.serialChoices, "serial")
            enabled: page.system.available && page.value("serial") !== undefined
            accessory: ListRow.Chevron
            onClicked: page.choose(serialRow, "serial", "Serial Port", page.serialChoices)
            Keys.onReturnPressed: click()
        }
        Switch {
            objectName: "item-camera"

            setting: "camera"
            text: "Camera"
            subtitle: "Look for a Raspberry Pi camera at startup"
        }
    }

    GroupedList {
        width: parent.width
        header: "Remote Access"
        footer: "Anyone on the network who knows the name and the password of a person who can log in here can use "
                + "these."

        Switch {
            objectName: "item-ssh"

            setting: "ssh"
            text: "SSH"
            // How to use it, once it is on.
            subtitle: checked && page.address !== "" ? "ssh " + page.system.userName + "@" + page.address
                                                     : "A terminal, from another computer"
        }
        Switch {
            objectName: "item-vnc"

            setting: "vnc"
            text: "VNC"
            subtitle: page.system.busy.includes("vnc") && checked
                      ? "Turning on\u2026 The first time this can take a few minutes."
                      : checked && page.address !== "" ? "At " + page.address + ", with a VNC viewer"
                                                       : "This screen, from another computer"
        }
    }

    GroupedList {
        objectName: "bootGroup"

        width: parent.width
        header: "At Startup"
        footer: {
            const notes = [];
            if (page.value("bootTo") === "console")
                notes.push("To have the desktop back, log in on the console, type \u201Csystemctl set-default "
                           + "graphical.target\u201D and restart.");
            if ((page.value("autologin") ?? "") !== "")
                notes.push("Anyone who switches this computer on can use it without a password.");
            return notes.join(" ");
        }

        ListRow {
            id: bootRow
            objectName: "item-boot"

            text: "Start To"
            value: page.textOf(page.bootChoices, "bootTo")
            enabled: page.system.available && page.value("bootTo") !== undefined
            accessory: ListRow.Chevron
            onClicked: page.choose(bootRow, "bootTo", "Start To", page.bootChoices)
            Keys.onReturnPressed: click()
        }
        ListRow {
            id: autologinRow
            objectName: "item-autologin"

            readonly property string who: page.value("autologin") ?? ""

            text: "Log In Automatically"
            subtitle: who === "" ? "" : "As " + who
            accessory: ListRow.Toggle
            enabled: page.system.available && page.value("autologin") !== undefined
            onToggled: page.change("autologin", checked ? page.system.userName : "")

            Binding on checked {
                value: autologinRow.who !== ""
            }
        }
    }

    overlay: [
        ChoiceSheet {
            id: choiceSheet

            property string setting: ""

            // As high as its longest list.
            detent: Math.min(0.9, 260 / Math.max(1, height))
            onRejected: page.giveBackKeyboard()
            onChosen: value => {
                page.giveBackKeyboard();
                page.change(setting, value);
            }
        },
        Alert {
            id: messageAlert

            buttons: [{ text: "OK", role: "default" }]
            onClicked: page.giveBackKeyboard()
        }
    ]
}
