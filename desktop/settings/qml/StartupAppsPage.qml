// Startup Apps: what opens by itself when the person logs in. A switch turns
// one off and keeps it in the list; a tap on its name offers to take it out.
//
// They are files of the person's own (StartupApps), so no password is asked
// for, and others on the computer have a list of their own. The shell opens
// them once the desktop is there.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import "typing.js" as Typing

DetailPage {
    id: page

    readonly property alias startup: startupApps
    // For tests.
    readonly property alias addSheet: addSheet
    readonly property alias removeAlert: removeAlert
    readonly property alias messageAlert: messageAlert

    // The one that a question is about.
    property var app: ({})
    // What had the keyboard last, by name: the rows are made anew when one
    // of them changes.
    property string lastName: ""
    onKeyboardItemChanged: {
        if (isSetting(keyboardItem))
            lastName = keyboardItem.objectName;
    }

    // The keyboard to a row or its switch, or to Add App when it is gone.
    function keepKeyboard(name: string) {
        const row = findItem(appList, name);
        (row ?? addRow).forceActiveFocus();
    }

    function setOn(id: string, on: bool) {
        startupApps.setOn(id, on);
        keepKeyboard("switch-" + id);
    }

    function askRemove(app) {
        page.app = app;
        removeAlert.open();
    }

    function openAdd() {
        addRow.forceActiveFocus();
        search.clear();
        addSheet.used = true;
        addSheet.revision++;
        appView.currentIndex = 0;
        appView.positionViewAtBeginning();
        addSheet.open();
        // Not the search field, which would bring up the on-screen keyboard.
        appView.forceActiveFocus();
    }

    // After an app added itself, say, with the page open.
    function keepKeyboardHere() {
        if (activeFocus && !isSetting(keyboardItem))
            keepKeyboard(lastName);
    }

    StartupApps {
        id: startupApps

        onListChanged: Qt.callLater(page.keepKeyboardHere)
        onFailed: message => {
            messageAlert.message = message;
            messageAlert.open();
        }
    }

    GroupedList {
        id: appList
        objectName: "item-apps"

        width: parent.width
        header: "Open at Login"
        footer: "They open one after another, once the desktop is there. An app can also add itself: a notification tells you when one does."

        Repeater {
            model: startupApps.list

            ListRow {
                id: row

                required property var modelData

                objectName: "app-" + modelData.id
                text: modelData.name
                subtitle: modelData.added ? "" : "Added by the app"
                iconSource: Icons.url(modelData.icon)
                // One without a picture of its own.
                glyph: iconSource.toString() === "" ? "grid" : ""
                // Room for the switch, which takes its own taps.
                rightPadding: Theme.space.md + onSwitch.width + Theme.space.sm
                onClicked: {
                    forceActiveFocus();
                    page.askRemove(modelData);
                }
                Keys.onReturnPressed: click()
                Keys.onEnterPressed: click()
                Keys.onDeletePressed: click()

                Toggle {
                    id: onSwitch
                    objectName: "switch-" + row.modelData.id

                    anchors.right: parent.right
                    anchors.rightMargin: Theme.space.md
                    height: parent.height
                    focusPolicy: Qt.TabFocus
                    checked: row.modelData.on
                    Accessible.name: row.text
                    // Once the switch is done with it: the row goes.
                    onToggled: Qt.callLater(page.setOn, row.modelData.id, checked)
                }
            }
        }
        InfoRow {
            objectName: visible ? "noApps" : ""

            visible: startupApps.list.length === 0
            text: "No app opens at login"
        }
    }

    GroupedList {
        width: parent.width

        ListRow {
            id: addRow
            objectName: "item-add-app"

            // The keyboard starts here while there are no apps.
            focus: true
            text: "Add App\u2026"
            accessory: ListRow.Chevron
            onClicked: page.openAdd()
            Keys.onReturnPressed: click()
            Keys.onEnterPressed: click()
        }
    }

    overlay: [
        // The apps there are, with a search field.
        Sheet {
            id: addSheet

            // Opened once: the apps are not read with the page, which would
            // take longer to show.
            property bool used: false
            // Read again each time it opens: an app may be new.
            property int revision: 0

            function found(text, revision) {
                return startupApps.matching(text);
            }

            function choose(id) {
                close();
                startupApps.add(id);
                page.keepKeyboard("app-" + id);
            }

            title: "Add App"
            cancelText: "Cancel"
            detent: 0.9
            onRejected: page.giveBackKeyboard()

            SearchField {
                id: search
                objectName: "appSearch"

                x: Theme.space.margin
                y: Theme.space.sm
                width: parent.width - 2 * Theme.space.margin
                placeholderText: "Search Apps"
                Keys.onDownPressed: {
                    appView.currentIndex = 0;
                    appView.forceActiveFocus();
                }
                onAccepted: {
                    if (appView.count > 0)
                        addSheet.choose(appView.model[0].id);
                }
            }

            ListView {
                id: appView
                objectName: "appList"

                anchors.top: search.bottom
                anchors.topMargin: Theme.space.sm
                anchors.bottom: parent.bottom
                width: parent.width
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: addSheet.used ? addSheet.found(search.text, addSheet.revision) : []
                keyNavigationEnabled: true
                Keys.onPressed: event => event.accepted = Typing.search(event, search)
                Keys.onUpPressed: event => {
                    if (currentIndex <= 0)
                        search.forceActiveFocus();
                    else
                        event.accepted = false;
                }

                delegate: ListRow {
                    id: candidate

                    required property var modelData

                    objectName: "add-" + modelData.id
                    width: ListView.view.width
                    text: modelData.name
                    iconSource: Icons.url(modelData.icon)
                    glyph: iconSource.toString() === "" ? "grid" : ""
                    focus: ListView.isCurrentItem
                    onClicked: addSheet.choose(candidate.modelData.id)
                    Keys.onReturnPressed: addSheet.choose(candidate.modelData.id)
                    Keys.onEnterPressed: addSheet.choose(candidate.modelData.id)
                }
            }
            Label {
                objectName: "nothingFound"

                anchors.top: search.bottom
                anchors.topMargin: Theme.space.xl
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                visible: addSheet.used && appView.count === 0
                color: Theme.color.secondaryLabel
                text: "No Apps Found"
            }
        },

        Alert {
            id: removeAlert
            objectName: "removeAlert"

            title: "Remove " + (page.app.name ?? "") + " from the list?"
            message: page.app.added ? "It no longer opens at login. The app stays installed."
                                    : "It added itself, and may do so again. To keep it from opening, turn it off instead."
            buttons: [{ text: "Cancel", role: "cancel" }, { text: "Remove", role: "destructive" }]
            onClicked: index => {
                if (index === 1) {
                    startupApps.remove(page.app.id);
                    page.keepKeyboard("app-" + page.app.id);
                } else {
                    page.giveBackKeyboard();
                }
            }
        },

        Alert {
            id: messageAlert
            objectName: "messageAlert"

            title: "Could not change it"
            buttons: [{ text: "OK", role: "default" }]
            onClicked: page.giveBackKeyboard()
        }
    ]
}
