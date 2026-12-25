// Software Update: looks for updates when it is opened, lists what
// installing them does, and installs them, with how far it is. PackageKit
// does it (SoftwareUpdates); an installation goes on when the page is left
// or Settings is closed. Updates of the kernel and the desktop wait for a
// restart: the bar at the bottom offers it (DetailPage).
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

DetailPage {
    id: page

    required property SoftwareUpdates updates
    readonly property alias system: systemSettings
    // For tests.
    readonly property alias confirmAlert: confirmAlert
    readonly property alias messageAlert: messageAlert

    // As many as fit at a glance; the rest after Show All.
    readonly property int glance: 8
    property bool showAll: false
    readonly property int count: updates.changes.length

    readonly property string title: {
        switch (updates.state) {
        case SoftwareUpdates.Checking:
            return "Checking for Updates\u2026";
        case SoftwareUpdates.UpToDate:
            return updates.installed > 0 ? packages(updates.installed) + " Updated" : "mFruit OS Is Up to Date";
        case SoftwareUpdates.Available:
            return count === 1 ? "1 Update Available" : count + " Updates Available";
        case SoftwareUpdates.Preparing:
            return "Preparing\u2026";
        case SoftwareUpdates.Waiting:
            return "Waiting for Another Installation\u2026";
        case SoftwareUpdates.Downloading:
            return "Downloading\u2026";
        case SoftwareUpdates.Installing:
            return "Installing\u2026";
        default:
            return updates.missing ? "Updates Are Not Available" : "Could Not Check for Updates";
        }
    }
    readonly property string detail: {
        if (updates.state === SoftwareUpdates.Available)
            return updates.downloadSize === "" ? "" : updates.downloadSize + " to download";
        const parts = [];
        if (updates.installing && updates.progress >= 0)
            parts.push(Math.round(updates.progress * 100) + "%");
        if (updates.installing && updates.current !== "")
            parts.push(updates.current);
        return parts.join(" \u00B7 ");
    }

    function packages(number) {
        return number === 1 ? "1 Package" : number + " Packages";
    }

    // "a, b and c", or "a, b, c and 4 more".
    function list(names) {
        const most = 5;
        const shown = names.length > most + 1 ? names.slice(0, most).concat([names.length - most + " more"]) : names;
        return shown.length === 1 ? shown[0] : shown.slice(0, -1).join(", ") + " and " + shown[shown.length - 1];
    }

    function act() {
        lastSetting = actionRow;
        if (updates.state === SoftwareUpdates.Available) {
            if (updates.removals.length > 0)
                confirmAlert.open();
            else
                updates.install();
        } else if (updates.installing) {
            updates.cancel();
        } else {
            updates.check();
        }
    }

    // Not in the middle of an installation.
    restartSystem: updates.busy ? null : systemSettings
    restartReason: updates.restartNeeded ? "The updates take effect when the computer restarts." : ""

    SystemSettings {
        id: systemSettings
    }

    Connections {
        target: systemSettings

        function onFailed(name: string, message: string) {
            messageAlert.title = "Could not restart";
            messageAlert.message = message;
            messageAlert.open();
        }
    }

    GroupedList {
        width: parent.width
        footer: {
            if (page.updates.missing)
                return "PackageKit, which installs them, is not on this computer.";
            if (page.updates.installing)
                return "Leave this computer switched on until this is finished. You can go on using it, and close "
                       + "Settings.";
            const notes = [];
            if (page.updates.problem !== "")
                notes.push(page.updates.problem);
            if (page.updates.heldBack === 1)
                notes.push("1 more update waits for something that is not available yet.");
            else if (page.updates.heldBack > 1)
                notes.push(page.updates.heldBack + " more updates wait for something that is not available yet.");
            return notes.join(" ");
        }

        InfoRow {
            objectName: "updateStatus"

            glyph: "update"
            glyphColor: page.updates.problem !== "" ? Theme.color.orange
                        : page.updates.state === SoftwareUpdates.UpToDate ? Theme.color.green : Theme.color.accent
            text: page.title
            subtitle: page.detail
        }
        ProgressRow {
            objectName: "updateProgress"

            visible: page.updates.busy
            text: page.title
            progress: page.updates.progress
        }
        ListRow {
            id: actionRow
            objectName: "item-check"

            visible: !page.updates.installing || page.updates.canCancel
            enabled: page.updates.state !== SoftwareUpdates.Checking
            text: page.updates.installing ? "Stop" : page.updates.state === SoftwareUpdates.Available
                                                     ? "Update Now" : "Check for Updates"
            // The keyboard starts here.
            focus: true
            onClicked: page.act()
            Keys.onReturnPressed: click()
        }
    }

    GroupedList {
        objectName: "updateList"

        width: parent.width
        visible: page.count > 0
        header: page.updates.installing ? "Being Installed" : "To Be Installed"

        Repeater {
            model: page.showAll || page.count <= page.glance + 1 ? page.updates.changes
                                                                 : page.updates.changes.slice(0, page.glance)

            InfoRow {
                required property var modelData

                objectName: "update-" + modelData.name
                text: modelData.name
                subtitle: modelData.summary === "" ? modelData.version : modelData.version + " \u00B7 "
                                                                         + modelData.summary
            }
        }
        ListRow {
            objectName: "showAllUpdates"

            visible: !page.showAll && page.count > page.glance + 1
            text: "Show All " + page.count
            accessory: ListRow.Chevron
            onClicked: page.showAll = true
            Keys.onReturnPressed: click()
        }
    }

    GroupedList {
        objectName: "removalList"

        width: parent.width
        visible: page.updates.removals.length > 0
        header: page.updates.installing ? "Being Removed" : "To Be Removed"
        footer: "These do not fit with the updates."

        Repeater {
            model: page.updates.removals

            InfoRow {
                required property string modelData

                objectName: "removal-" + modelData
                text: modelData
            }
        }
    }

    overlay: [
        Alert {
            id: confirmAlert

            title: page.updates.removals.length === 1 ? "Remove 1 package?"
                                                      : "Remove " + page.updates.removals.length + " packages?"
            message: page.updates.removals.length === 0 ? ""
                     : "Installing the updates removes " + page.list(page.updates.removals) + "."
            buttons: [{ text: "Cancel", role: "cancel" }, { text: "Update", role: "default" }]
            onClicked: index => {
                page.giveBackKeyboard();
                if (index === 1)
                    page.updates.install();
            }
        },
        Alert {
            id: messageAlert

            buttons: [{ text: "OK", role: "default" }]
            onClicked: page.giveBackKeyboard()
        }
    ]
}
