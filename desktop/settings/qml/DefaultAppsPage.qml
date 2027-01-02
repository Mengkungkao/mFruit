// Default Apps: what opens the person's links and files. A row for each kind,
// with the app in use; a tap on it lists the others there are, and mFruit
// Store, where there may be more.
//
// The choice is a file of the person's own (DefaultApps), which every app goes
// by, so no password is asked for, and others on the computer have their own.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

DetailPage {
    id: page

    readonly property alias defaults: defaultApps
    // For tests.
    readonly property alias choiceSheet: choiceSheet
    readonly property alias messageAlert: messageAlert

    function openChoices(row, kind) {
        lastSetting = row;
        choiceSheet.kind = kind;
        choiceSheet.show(row.text, defaultApps.choices(kind).map(app => ({
            value: app.id,
            text: app.name,
            detail: "",
            icon: app.icon,
            current: app.current
        })).concat([{
            // No app's desktop file has this name.
            value: "",
            text: "Find an App in mFruit Store",
            detail: "",
            icon: "org.mfruitos.Store",
            current: false
        }]));
    }

    component AppRow: ListRow {
        id: row

        required property string kind
        readonly property var app: defaultApps.apps[kind] ?? ({})

        objectName: "item-" + kind
        value: app.name ?? "No App"
        accessory: ListRow.Chevron
        onClicked: page.openChoices(row, kind)
        Keys.onReturnPressed: click()
        Keys.onEnterPressed: click()
    }

    DefaultApps {
        id: defaultApps

        onFailed: message => {
            messageAlert.message = message;
            messageAlert.open();
        }
    }

    GroupedList {
        width: parent.width
        header: "Links"

        AppRow {
            focus: true
            kind: "browser"
            text: "Web Browser"
        }
        AppRow {
            kind: "email"
            text: "Email"
        }
    }

    GroupedList {
        width: parent.width
        header: "Files"
        footer: "Every app on this computer opens your links and files with these. Other people who log in here choose their own."

        AppRow {
            kind: "pictures"
            text: "Pictures"
        }
        AppRow {
            kind: "pdf"
            text: "PDFs"
        }
        AppRow {
            kind: "music"
            text: "Music"
        }
        AppRow {
            kind: "videos"
            text: "Videos"
        }
        AppRow {
            kind: "text"
            text: "Text Files"
        }
        AppRow {
            kind: "folders"
            text: "Folders"
        }
    }

    overlay: [
        ChoiceSheet {
            id: choiceSheet

            property string kind: ""

            onChosen: app => {
                page.giveBackKeyboard();
                if (app === "")
                    defaultApps.openStore();
                else
                    defaultApps.choose(kind, app);
            }
            onRejected: page.giveBackKeyboard()
        },

        Alert {
            id: messageAlert
            objectName: "messageAlert"

            title: "That did not work"
            buttons: [{ text: "OK", role: "default" }]
            onClicked: page.giveBackKeyboard()
        }
    ]
}
