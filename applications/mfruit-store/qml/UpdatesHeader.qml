// Above the apps of the Updates page: how many updates there are, with Update
// All; while they install, how far that is, with Stop; what went wrong; and
// that they wait for a restart.
//
// Keys: Down from the search field goes to its button, and from there to the
// apps; Up goes back.
import QtQuick
import MFruit

Item {
    id: header

    required property Store store
    readonly property SoftwareUpdates all: store.updates
    // The rows under it are apps with an update.
    property int appCount: 0
    readonly property int added: store.otherUpdates.filter(update => update.added).length

    // Nothing but mFruit apps has an update, which SoftwareUpdates knows
    // nothing of.
    readonly property bool appsOnly: all.state === SoftwareUpdates.UpToDate && store.appUpdateCount > 0

    // From an earlier check. How many there were by the lists that were here
    // before the first one is not said: they may be old.
    readonly property bool knowsSome: store.updatesChecked && store.updateCount > 0

    readonly property string title: {
        switch (all.state) {
        case SoftwareUpdates.Available:
            return available();
        case SoftwareUpdates.UpToDate:
            if (appsOnly)
                return available();
            return all.installed === 0 ? "Everything Is Up to Date"
                                       : all.installed === 1 ? "1 Package Updated" : all.installed + " Packages Updated";
        case SoftwareUpdates.Preparing:
            return "Preparing\u2026";
        case SoftwareUpdates.Waiting:
            return "Waiting for another update to finish";
        case SoftwareUpdates.Downloading:
            return "Downloading\u2026";
        case SoftwareUpdates.Installing:
            return "Installing\u2026";
        case SoftwareUpdates.Checking:
            return knowsSome ? available() : "Checking for Updates\u2026";
        default:
            return all.missing ? "Updates Are Not Available"
                               : all.problem !== "" ? "Could Not Check for Updates" : "Checking for Updates\u2026";
        }
    }
    readonly property string detail: {
        if (all.missing)
            return "PackageKit, which installs them, is not on this computer.";
        const parts = [];
        if (all.installing) {
            if (all.progress >= 0)
                parts.push(Math.round(all.progress * 100) + "%");
            if (all.current !== "")
                parts.push(all.current);
        } else if (all.state === SoftwareUpdates.Checking && knowsSome) {
            parts.push("Checking for more\u2026");
        } else if (all.state === SoftwareUpdates.Available) {
            if (all.downloadSize !== "")
                parts.push(all.downloadSize + " to download");
            if (added > 0)
                parts.push(added === 1 ? "1 new package" : added + " new packages");
        }
        return parts.join(" \u00B7 ");
    }

    // Update All was pressed: the view asks first when that removes something.
    signal updateAll()
    signal restart()
    // The keyboard is to go to the apps, or back to the search field.
    signal entered()
    signal exited()

    // The keyboard comes to its button; false when that can do nothing now.
    function takeKeyboard() {
        if (button.enabled)
            button.forceActiveFocus(Qt.TabFocusReason);
        return button.enabled;
    }

    function available() {
        return store.updateCount === 1 ? "1 Update Available" : store.updateCount + " Updates Available";
    }

    function act() {
        if (all.installing)
            all.cancel();
        else if (all.state === SoftwareUpdates.Available || appsOnly)
            updateAll();
        else
            all.check();
    }

    implicitHeight: column.height + Theme.space.md

    Column {
        id: column

        x: Theme.space.xs
        width: parent.width - 2 * x
        spacing: Theme.space.md

        Rectangle {
            width: parent.width
            height: card.height + 2 * Theme.space.md
            radius: Theme.radius.card
            color: Theme.color.secondaryGroupedBackground

            Column {
                id: card

                x: Theme.space.md
                y: Theme.space.md
                width: parent.width - 2 * x
                spacing: Theme.space.sm

                Item {
                    width: parent.width
                    height: Math.max(words.height, button.height)

                    Column {
                        id: words

                        anchors.left: parent.left
                        anchors.right: button.left
                        anchors.rightMargin: Theme.space.sm
                        anchors.verticalCenter: parent.verticalCenter

                        Label {
                            objectName: "updatesTitle"

                            width: parent.width
                            textStyle: Theme.type.headline
                            wrapMode: Text.Wrap
                            text: header.title
                            Accessible.role: Accessible.Heading
                        }
                        Label {
                            objectName: "updatesDetail"

                            width: parent.width
                            visible: text !== ""
                            textStyle: Theme.type.footnote
                            color: Theme.color.secondaryLabel
                            // The names of packages come and go too fast for
                            // a line more or less.
                            wrapMode: header.all.installing ? Text.NoWrap : Text.Wrap
                            elide: Text.ElideRight
                            text: header.detail
                        }
                    }
                    PillButton {
                        id: button
                        objectName: "updateAll"

                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        plain: header.all.state !== SoftwareUpdates.Available && !header.appsOnly
                        enabled: header.all.installing ? header.all.canCancel
                                 : header.all.state === SoftwareUpdates.Available ? header.store.canUpdateAll
                                 : !header.all.busy && !(header.appsOnly && header.store.busy)
                        text: header.all.installing ? "Stop"
                              : header.all.state === SoftwareUpdates.Available || header.appsOnly
                                || (header.all.busy && header.store.updateCount > 0) ? "Update All" : "Check Again"
                        onClicked: header.act()
                        Keys.onDownPressed: header.entered()
                        Keys.onUpPressed: header.exited()
                    }
                }
                ProgressRow {
                    objectName: "updatesProgress"

                    // To the card's edges, as its own margins are there.
                    x: -Theme.space.md
                    width: parent.width + 2 * Theme.space.md
                    visible: header.all.installing
                    height: 20
                    text: header.title
                    progress: header.all.progress
                    last: true
                }
                Label {
                    objectName: "updatesNote"

                    width: parent.width
                    visible: text !== ""
                    textStyle: Theme.type.footnote
                    color: Theme.color.secondaryLabel
                    wrapMode: Text.Wrap
                    text: header.all.installing ? "Leave this computer switched on until this is finished. You can go "
                                                  + "on using it, and close mFruit Store."
                                                : header.all.problem
                }
            }
        }

        Rectangle {
            objectName: "restartCard"

            width: parent.width
            height: Math.max(restartText.height, restartButton.height) + 2 * Theme.space.md
            radius: Theme.radius.card
            color: Theme.color.secondaryGroupedBackground
            visible: header.all.restartNeeded && !header.all.installing

            Label {
                id: restartText

                anchors.left: parent.left
                anchors.leftMargin: Theme.space.md
                anchors.right: restartButton.left
                anchors.rightMargin: Theme.space.sm
                anchors.verticalCenter: parent.verticalCenter
                textStyle: Theme.type.body
                wrapMode: Text.Wrap
                text: "The updates take effect when the computer restarts."
            }
            PillButton {
                id: restartButton
                objectName: "restart"

                anchors.right: parent.right
                anchors.rightMargin: Theme.space.md
                anchors.verticalCenter: parent.verticalCenter
                plain: true
                // Not in the middle of an app's installation.
                enabled: !header.store.busy
                text: "Restart\u2026"
                onClicked: header.restart()
                Keys.onDownPressed: header.entered()
            }
        }

        Label {
            width: parent.width
            visible: header.appCount > 0
            textStyle: Theme.type.title3
            text: "Apps"
            Accessible.role: Accessible.Heading
        }
    }
}
