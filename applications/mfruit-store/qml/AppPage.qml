// An app's page: what it is, the buttons to install, open and update it, how
// far that is, its pictures, and removing it. Software does it; it goes on
// when the page is left.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

StackPage {
    id: page

    required property Store store
    // Of AppList.app(): id, name, summary, description, developer, icon...
    required property var app
    required property Software software
    property real margin: Theme.space.margin
    readonly property bool installed: software.state === Software.Installed
    readonly property bool canUpdate: installed && software.newVersion !== ""
    readonly property bool canRemove: software.removable && !software.busy
    readonly property bool canGoBack: software.versionBefore !== "" && !software.busy
    // Its own script installs it: see PiApps.
    readonly property bool fromPiApps: app.origin === "pi-apps"
    readonly property bool fromMFruit: app.origin === "mfruit"
    // For tests.
    readonly property alias confirmAlert: confirmAlert
    readonly property alias messageAlert: messageAlert

    readonly property string activityText: {
        switch (software.activity) {
        case Software.Preparing:
            return "Preparing\u2026";
        case Software.Waiting:
            return "Waiting for another update to finish";
        case Software.Downloading:
            return "Downloading\u2026";
        case Software.Installing:
            return "Installing\u2026";
        case Software.Removing:
            return "Removing\u2026";
        default:
            return "";
        }
    }

    signal back()

    // "a", "a and b", "a, b and c": every one of them.
    function list(names) {
        return names.length === 1 ? names[0] : names.slice(0, -1).join(", ") + " and " + names[names.length - 1];
    }

    // Install or update, after a question when something has to go for it.
    function get() {
        if (software.replaced.length > 0)
            confirmAlert.ask(canUpdate ? "Update" : "Install");
        else if (canUpdate)
            software.update();
        else
            software.install();
    }

    // The keyboard goes to the first button there is, but not from the page
    // that this one is already leaving for.
    function focusButton() {
        if (leaving)
            return;
        const button = [getButton, openButton, cancelRow, removeRow].find(b => b.visible && b.enabled);
        if (button !== undefined)
            button.forceActiveFocus();
        else
            forceActiveFocus();
    }

    // What the keyboard is on is seen.
    readonly property Item keyboardItem: Window.activeFocusItem
    onKeyboardItemChanged: {
        let item = keyboardItem;
        while (item !== null && item !== content)
            item = item.parent;
        if (item === null || keyboardItem === content)
            return;
        const top = keyboardItem.mapToItem(flick, 0, 0).y - Theme.space.md;
        const bottom = top + keyboardItem.height + 2 * Theme.space.md;
        if (top < 0 || keyboardItem.height > flick.height)
            flick.contentY = Math.max(0, flick.contentY + top);
        else if (bottom > flick.height)
            flick.contentY = Math.min(flick.contentHeight - flick.height, flick.contentY + bottom - flick.height);
    }

    onActiveFocusChanged: {
        if (activeFocus && !confirmAlert.opened && !messageAlert.opened)
            Qt.callLater(focusButton);
    }

    Connections {
        target: page.software

        // A button or a row that went away leaves the keyboard to the first
        // button there is.
        function onChanged() {
            if (page.activeFocus && page.above === null && !page.leaving)
                Qt.callLater(page.keepFocus);
        }
    }

    function keepFocus() {
        const item = Window.activeFocusItem;
        const lost = item === null || item === page || !item.visible;
        if (lost && !confirmAlert.opened && !messageAlert.opened)
            focusButton();
    }

    Connections {
        target: page.store
        enabled: page.above === null && !page.leaving

        function onOpenFailed(message: string) {
            messageAlert.message = message;
            messageAlert.open();
        }
    }

    NavigationBar {
        id: bar

        width: parent.width
        z: 1
        title: page.app.name
        titleShown: flick.contentY > heading.y + nameLabel.height
        lineShown: flick.contentY > 0
        backTitle: page.backTitle
        onBack: page.back()
    }

    BackSwipe {
        target: page
        onBack: page.back()
    }

    Flickable {
        id: flick
        objectName: "scroller"

        anchors.fill: parent
        anchors.topMargin: bar.height
        contentWidth: width
        contentHeight: content.height + 2 * Theme.space.xxl
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        Keys.onUpPressed: contentY = Math.max(0, contentY - 80)
        Keys.onDownPressed: contentY = Math.max(0, Math.min(contentHeight - height, contentY + 80))

        Column {
            id: content

            // Lines that are longer are hard to read.
            readonly property real textWidth: Math.min(width, 680)

            x: (flick.width - width) / 2
            y: Theme.space.md
            width: Math.min(flick.width - 2 * page.margin, 960)
            spacing: Theme.space.lg

            Item {
                id: heading

                readonly property bool large: content.width >= 560

                width: parent.width
                height: Math.max(icon.height, names.height)

                AppIcon {
                    id: icon

                    size: heading.large ? 128 : 96
                    source: page.app.icon
                    name: page.app.name
                    enabled: false
                }

                Column {
                    id: names

                    anchors.left: icon.right
                    anchors.leftMargin: heading.large ? Theme.space.xl : Theme.space.md
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter

                    Label {
                        id: nameLabel
                        objectName: "appName"

                        width: parent.width
                        textStyle: heading.large ? Theme.type.title1 : Theme.type.title2
                        emphasized: true
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        text: page.app.name
                        Accessible.role: Accessible.Heading
                    }
                    Label {
                        objectName: "summary"

                        width: parent.width
                        visible: text !== ""
                        textStyle: heading.large ? Theme.type.body : Theme.type.subheadline
                        wrapMode: Text.Wrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                        text: page.app.summary
                    }
                    Label {
                        objectName: "developer"

                        width: parent.width
                        visible: text !== ""
                        textStyle: Theme.type.subheadline
                        color: Theme.color.secondaryLabel
                        elide: Text.ElideRight
                        text: page.app.developer
                    }
                    Item {
                        width: 1
                        height: Theme.space.sm
                    }
                    Row {
                        spacing: Theme.space.sm

                        PillButton {
                            id: getButton
                            objectName: "getButton"

                            visible: !page.software.busy && (page.canUpdate
                                                             || page.software.state === Software.Available)
                            text: page.canUpdate ? "Update" : "Install"
                            onClicked: page.get()
                        }
                        PillButton {
                            id: openButton
                            objectName: "openButton"

                            visible: page.installed && (page.app.desktopId !== "" || page.software.opens !== "")
                                     && page.software.activity !== Software.Removing
                            plain: page.canUpdate || page.software.busy
                            text: "Open"
                            onClicked: page.store.open(page.app.id)
                        }
                        Label {
                            objectName: "unavailable"

                            visible: page.software.state === Software.Unavailable && !page.software.busy
                            textStyle: Theme.type.subheadline
                            color: Theme.color.secondaryLabel
                            text: "Not available for this computer"
                        }
                    }
                }
            }

            // While it works.
            GroupedList {
                objectName: "activity"

                width: content.textWidth
                visible: page.software.busy
                footer: page.software.activity === Software.Waiting
                        ? "Something else is being installed or updated. This goes on by itself afterwards."
                        : "Leave this computer switched on until this is finished. You can go on using it, and close "
                          + "mFruit Store."

                InfoRow {
                    objectName: "activityRow"

                    // Without an icon: in a narrow window the text needs the room.
                    text: page.activityText
                    value: page.software.progress >= 0 ? Math.round(page.software.progress * 100) + "%" : ""
                }
                ProgressRow {
                    objectName: "progressRow"

                    text: page.activityText
                    progress: page.software.progress
                }
                ListRow {
                    id: cancelRow
                    objectName: "cancelRow"

                    visible: page.software.canCancel
                    text: "Cancel"
                    onClicked: page.software.cancel()
                    Keys.onReturnPressed: click()
                    Keys.onEnterPressed: click()
                }
            }

            Label {
                objectName: "piAppsWarning"

                width: content.textWidth
                visible: page.fromPiApps
                textStyle: Theme.type.subheadline
                color: Theme.color.secondaryLabel
                wrapMode: Text.Wrap
                text: "From Pi-Apps, not from Debian. A script by the people of Pi-Apps installs it. mFruit OS does not "
                      + "check that script, and it gets full control of this computer once you enter your password."
            }

            // What the app's own script says, while it works and afterwards.
            GroupedList {
                width: content.textWidth
                visible: page.software.lastLine !== ""

                ListRow {
                    id: detailsRow
                    objectName: "detailsRow"

                    property bool open: false

                    text: open ? "Hide Details" : "Show Details"
                    onClicked: open = !open
                    Keys.onReturnPressed: click()
                    Keys.onEnterPressed: click()
                }
                Item {
                    width: parent.width
                    height: lastLine.height + 2 * Theme.space.sm
                    visible: !detailsRow.open

                    Label {
                        id: lastLine
                        objectName: "lastLine"

                        x: Theme.space.md
                        y: Theme.space.sm
                        width: parent.width - 2 * Theme.space.md
                        textStyle: Theme.type.footnote
                        color: Theme.color.secondaryLabel
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: page.software.lastLine
                    }
                }
                Item {
                    width: parent.width
                    height: details.height + 2 * Theme.space.sm
                    visible: detailsRow.open

                    Label {
                        id: details
                        objectName: "details"

                        x: Theme.space.md
                        y: Theme.space.sm
                        width: parent.width - 2 * Theme.space.md
                        textStyle: Theme.type.footnote
                        color: Theme.color.secondaryLabel
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                        // Only laid out while it is seen.
                        text: detailsRow.open ? page.software.output : ""
                    }
                }
            }

            // Why it did not work.
            Rectangle {
                objectName: "problem"

                width: content.textWidth
                height: problemText.height + 2 * Theme.space.md
                visible: page.software.problem !== "" && !page.software.busy
                radius: Theme.radius.card
                color: Theme.color.secondaryGroupedBackground

                Glyph {
                    x: Theme.space.md
                    y: Theme.space.md
                    name: "info"
                    size: 22
                    color: Theme.color.orange
                }
                Label {
                    id: problemText
                    objectName: "problemText"

                    x: Theme.space.md + 22 + Theme.space.sm
                    y: Theme.space.md
                    width: parent.width - x - Theme.space.md
                    wrapMode: Text.Wrap
                    text: page.software.problem
                    Accessible.role: Accessible.AlertMessage
                }
            }

            Facts {
                objectName: "facts"

                width: parent.width
                facts: {
                    const software = page.software;
                    // What it is still asking for keeps its place.
                    const later = software.looking ? "\u2026" : "";
                    const here = page.installed && !page.canUpdate;
                    return [{ label: "Version", value: software.version || later },
                            here ? { label: "Size", value: software.installedSize }
                                 : { label: "Download", value: software.downloadSize || later },
                            { label: "Category", value: page.app.category },
                            { label: "From", value: page.fromPiApps ? "Pi-Apps" : page.fromMFruit ? "mFruit OS" : "" }].filter(fact => fact.value);
                }
            }

            // From edge to edge.
            Screenshots {
                objectName: "screenshots"

                x: -content.x
                width: flick.width
                margin: content.x
                mostHeight: heading.large ? 320 : 220
                pictures: AppPictures {
                    app: page.app
                }
            }

            // The words, and beside them or below what there is to know.
            Item {
                id: about

                readonly property bool beside: width >= 720

                width: parent.width
                height: beside ? Math.max(words.height, rows.height) : rows.y + rows.height

                Label {
                    id: words
                    objectName: "description"

                    width: about.beside ? Math.min(content.textWidth, rows.x - Theme.space.xxl) : content.textWidth
                    height: text === "" ? 0 : implicitHeight
                    textStyle: Theme.type.body
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                    text: page.app.description
                }

                Column {
                    id: rows

                    x: about.beside ? about.width - width : 0
                    y: about.beside || words.height === 0 ? 0 : words.height + Theme.space.lg
                    width: about.beside ? 300 : content.textWidth
                    spacing: Theme.space.lg

                    GroupedList {
                        width: parent.width
                        header: "Information"
                        footer: "Apps are not kept apart from your files. An app can read and change what you can."

                        InfoRow {
                            objectName: "versionRow"

                            visible: page.software.version !== ""
                            text: "Version"
                            value: page.software.version
                        }
                        InfoRow {
                            objectName: "newVersionRow"

                            visible: page.canUpdate
                            text: "Update"
                            value: page.software.newVersion
                        }
                        InfoRow {
                            objectName: "sizeRow"

                            visible: page.software.installedSize !== ""
                            text: "Size"
                            value: page.software.installedSize
                        }
                        InfoRow {
                            objectName: "downloadRow"

                            visible: page.software.downloadSize !== "" && !page.software.busy
                            text: "To Download"
                            value: page.software.downloadSize
                        }
                        InfoRow {
                            objectName: "extraRow"

                            visible: page.software.extraCount > 0 && !page.software.busy
                            text: "Also Installed"
                            value: page.software.extraCount === 1 ? "1 package" : page.software.extraCount + " packages"
                        }
                        InfoRow {
                            objectName: "originRow"

                            visible: page.fromPiApps || page.fromMFruit
                            text: "From"
                            value: page.fromMFruit ? "mFruit OS" : "Pi-Apps"
                        }
                        InfoRow {
                            objectName: "packageRow"

                            visible: !page.fromPiApps && !page.fromMFruit
                            text: "Debian Package"
                            value: page.app.package
                        }
                    }

                    GroupedList {
                        objectName: "uses"

                        width: parent.width
                        visible: page.app.uses.length > 0
                        header: "What It Uses"
                        footer: "As the app says itself. mFruit OS does not hold it to that."

                        Repeater {
                            model: page.app.uses

                            InfoRow {
                                required property string modelData

                                text: modelData
                            }
                        }
                    }

                    GroupedList {
                        width: parent.width
                        visible: page.canGoBack || page.canRemove || page.software.required
                        footer: page.software.required ? "The desktop needs it, so it cannot be removed." : ""

                        ListRow {
                            objectName: "goBackRow"

                            visible: page.canGoBack
                            text: "Go Back to Version " + page.software.versionBefore
                            onClicked: confirmAlert.ask("Go Back")
                            Keys.onReturnPressed: click()
                            Keys.onEnterPressed: click()
                        }
                        ListRow {
                            id: removeRow
                            objectName: "removeRow"

                            visible: page.canRemove
                            text: "Remove " + page.app.name
                            onClicked: confirmAlert.ask("Remove")
                            Keys.onReturnPressed: click()
                            Keys.onEnterPressed: click()
                        }
                        InfoRow {
                            id: requiredRow
                            objectName: "requiredRow"

                            visible: page.software.required
                            text: "Comes with mFruit OS"
                        }
                    }
                }
            }
        }
    }

    // Before something is taken away.
    Alert {
        id: confirmAlert

        // "Install", "Update", "Go Back" or "Remove".
        property string action: ""

        function ask(what) {
            action = what;
            open();
        }

        z: 3
        title: action === "Go Back" ? "Go Back to Version " + page.software.versionBefore + "?"
                                    : action + " " + page.app.name + "?"
        message: {
            if (action === "Go Back") {
                return "It takes the place of version " + page.software.version
                       + ". What " + page.app.name + " has saved stays as it is.";
            }
            if (action !== "Remove") {
                return page.software.replaced.length === 0 ? ""
                       : "This removes " + page.list(page.software.replaced) + ".";
            }
            const others = page.software.alsoRemoved;
            return (others.length === 0 ? "" : "This also removes " + page.list(others) + ". ")
                   + "The files you made stay.";
        }
        buttons: [{ text: "Cancel", role: "cancel" },
                  { text: action, role: action === "Remove" ? "destructive" : "default" }]
        onClicked: index => {
            if (index === 1 && action === "Remove")
                page.software.remove();
            else if (index === 1 && action === "Go Back")
                page.software.goBack();
            else if (index === 1 && action === "Update")
                page.software.update();
            else if (index === 1)
                page.software.install();
            Qt.callLater(page.focusButton);
        }
    }

    Alert {
        id: messageAlert

        z: 3
        title: "Not Opened"
        buttons: [{ text: "OK", role: "default" }]
        onClicked: Qt.callLater(page.focusButton)
    }
}
