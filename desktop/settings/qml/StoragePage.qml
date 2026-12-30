// Storage: how much of the space on this computer is in use, what uses it,
// and what can be done about it: mFruit Store for the apps, the file manager
// for the person's files, clearing the packages apt has downloaded, which
// mfruitos-system does for a password (SystemSettings), and emptying the Bin,
// which asks first. The page is there at once; the numbers come as they are
// counted (Storage). Under it are the USB drives, to take out safely (Drives).
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

DetailPage {
    id: page

    required property Storage storage
    readonly property alias system: systemSettings
    readonly property alias drives: usbDrives
    // For tests.
    readonly property alias binAlert: binAlert
    readonly property alias messageAlert: messageAlert

    readonly property color appsShade: Theme.color.blue
    readonly property color filesShade: Theme.color.green
    readonly property color packagesShade: Theme.color.purple
    readonly property color binShade: Theme.color.orange
    // Everything has a size.
    readonly property bool counted: part("system").known
    // The drive that was taken out last, until there is another.
    property string ejected: ""

    function part(id) {
        return storage.parts.find(part => part.id === id) ?? { id: id, known: false, bytes: 0, text: "", share: 0 };
    }

    // What its row says; nothing is what it says when there is nothing.
    function size(id, nothing) {
        const part = page.part(id);
        return !part.known ? "Counting\u2026" : part.bytes === 0 && nothing ? nothing : part.text;
    }

    function tell(title, message) {
        messageAlert.title = title;
        messageAlert.message = message;
        messageAlert.open();
    }

    SystemSettings {
        id: systemSettings
    }

    Drives {
        id: usbDrives

        active: true
    }

    Connections {
        target: page.storage

        function onFailed(what: string, message: string) {
            page.tell(what === "bin" ? "Could not empty the Bin" : what === "files" ? "Could not open your files"
                                                                                     : "Could not open mFruit Store",
                      message);
        }
    }

    Connections {
        target: systemSettings

        function onDone(name: string) {
            if (name === "packages")
                page.storage.measure();
        }
        function onFailed(name: string, message: string) {
            page.tell("Could not clear the packages", message);
        }
    }

    Connections {
        target: usbDrives

        function onEjected(name: string) {
            page.ejected = name;
            // The row with the keyboard may have gone.
            if (!page.activeFocus && !messageAlert.opened)
                drivesGroup.forceActiveFocus();
        }
        function onFailed(name: string, message: string) {
            page.tell("Could not eject \u201C" + name + "\u201D", message);
        }
    }

    GroupedList {
        objectName: "spaceGroup"

        width: parent.width
        footer: page.storage.almostFull ? "This computer is almost full: apps and updates may not fit. Empty the Bin, "
                                          + "clear the downloaded packages, or remove apps and files you do not need."
                                        : ""

        SpaceRow {
            objectName: "item-used"

            storage: page.storage
            shades: ({ apps: page.appsShade, files: page.filesShade, packages: page.packagesShade,
                       bin: page.binShade })
        }
    }

    GroupedList {
        width: parent.width

        ListRow {
            id: appsRow
            objectName: "item-apps"

            glyph: "grid"
            glyphColor: page.appsShade
            text: "Apps"
            value: page.size("apps")
            accessory: ListRow.Chevron
            // The keyboard starts here.
            focus: true
            Accessible.description: value + ", opens mFruit Store"
            onClicked: page.storage.openApps()
            Keys.onReturnPressed: click()
        }
        ListRow {
            id: filesRow
            objectName: "item-files"

            glyph: "folder"
            glyphColor: page.filesShade
            text: "Your Files"
            value: page.size("files")
            accessory: ListRow.Chevron
            Accessible.description: value + ", opens the file manager"
            onClicked: {
                page.lastSetting = filesRow;
                page.storage.openFiles();
            }
            Keys.onReturnPressed: click()
        }
        ActionRow {
            objectName: "item-packages"

            readonly property bool clearing: page.system.busy.includes("packages")

            glyph: "package"
            glyphColor: page.packagesShade
            text: "Downloaded Packages"
            value: page.size("packages", "None")
            // Only mfruitos-system can.
            actionText: page.system.missing ? "" : clearing ? "Clearing\u2026" : "Clear"
            canAct: !clearing && page.part("packages").bytes > 0
            onActed: page.system.clearPackages()
        }
        ActionRow {
            objectName: "item-bin"

            glyph: "trash"
            glyphColor: page.binShade
            text: "Bin"
            value: page.size("bin", "Empty")
            actionText: page.storage.emptying ? "Emptying\u2026" : "Empty\u2026"
            canAct: !page.storage.emptying && page.part("bin").bytes > 0
            onActed: binAlert.open()
        }
        InfoRow {
            objectName: "systemRow"

            glyph: "gear"
            glyphColor: Theme.color.gray
            text: "System"
            value: page.size("system")
        }
    }

    GroupedList {
        id: drivesGroup
        objectName: "item-drives"

        readonly property bool ejecting: usbDrives.list.some(drive => drive.ejecting)

        width: parent.width
        header: "USB Drives"
        footer: ejecting ? "Leave it connected until it says that it can be unplugged."
                         : page.ejected !== "" ? "\u201C" + page.ejected + "\u201D can be unplugged now." : ""

        InfoRow {
            id: noDrives
            objectName: "noDrives"

            visible: usbDrives.list.length === 0
            text: "None Connected"
        }
        Repeater {
            // As many as there are, so that a change does not take the
            // keyboard from the others.
            model: usbDrives.list.length
            onItemAdded: page.ejected = ""

            ActionRow {
                required property int index
                readonly property var drive: usbDrives.list[index] ?? ({ id: "", name: "", text: "", ejecting: false })

                objectName: "drive-" + index
                glyph: "drive"
                glyphColor: Theme.color.teal
                text: drive.name
                subtitle: drive.text
                actionText: drive.ejecting ? "Ejecting\u2026" : "Eject"
                canAct: !drive.ejecting
                onActed: {
                    page.ejected = "";
                    usbDrives.eject(drive.id);
                }
            }
        }
    }

    overlay: [
        Alert {
            id: binAlert
            objectName: "binAlert"

            title: "Empty the Bin?"
            message: "What is in it is deleted for good. This cannot be undone."
            buttons: [{ text: "Cancel", role: "cancel" }, { text: "Empty", role: "destructive" }]
            onClicked: index => {
                page.giveBackKeyboard();
                if (index === 1)
                    page.storage.emptyBin();
            }
        },
        Alert {
            id: messageAlert

            buttons: [{ text: "OK", role: "default" }]
            onClicked: page.giveBackKeyboard()
        }
    ]
}
