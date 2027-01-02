// Users: who is logged in, with their picture, name, password and passcode,
// and everybody else. The account at the top of the list opens it; it has no
// row of its own there.
//
// What is the person's own changes at once; for anybody else mfruitos-system
// asks for an administrator's password (Users).
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

DetailPage {
    id: page

    required property Navigator navigator
    // The PictureChooser, once it was opened.
    property var chooser: null
    // Whom the sheets and questions are about: one of users.others.
    property var person: ({})
    // For tests.
    readonly property alias users: users

    function openChooser() {
        if (chooser === null) {
            const component = Qt.createComponent("MFruit.Settings", "PictureChooser");
            chooser = component.createObject(page, { nameFilters: ["Pictures (*.jpg *.jpeg *.png *.webp *.svg)"],
                                                     currentFolder: users.startFolder });
            if (chooser === null) {
                console.warn(component.errorString());
                tell("The pictures cannot be shown.");
                return;
            }
            chooser.accepted.connect(() => users.setOwnPicture(chooser.selectedFile));
            chooser.visibleChanged.connect(() => {
                // Unless a message about the picture has the keyboard.
                if (!chooser.visible && !messageAlert.opened)
                    pictureRow.forceActiveFocus();
            });
        }
        chooser.open();
    }

    function tell(message: string) {
        messageAlert.message = message;
        messageAlert.open();
    }

    function askName(uid: int, name: string) {
        nameSheet.uid = uid;
        nameField.text = name;
        nameSheet.open();
        nameField.forceActiveFocus();
        nameField.selectAll();
    }

    // uid -1: the person's own, which needs the old one.
    function askPassword(uid: int) {
        passwordSheet.uid = uid;
        passwordSheet.forget();
        passwordSheet.open();
        (uid < 0 ? oldField : freshField).forceActiveFocus();
    }

    function openPerson(person: var, row: Item) {
        page.person = person;
        row.forceActiveFocus();
        personSheet.show(person.name, [
            { value: "name", text: "Change Name\u2026", detail: "", current: false },
            person.administrator
            ? { value: "standard", text: "Make Standard User", detail: "They cannot install software or change the computer\u2019s settings.", current: false }
            : { value: "administrator", text: "Make Administrator", detail: "They can install software, and add and delete people.", current: false },
            { value: "password", text: "New Password\u2026", detail: "For when they forgot theirs.", current: false },
            { value: "delete", text: "Delete User\u2026", detail: "", current: false }
        ]);
    }

    function doToPerson(what: string) {
        if (what === "name")
            askName(person.uid, person.name);
        else if (what === "password")
            askPassword(person.uid);
        else if (what === "delete")
            deleteAlert.open();
        else
            users.setAdministrator(person.uid, what === "administrator");
    }

    // The rows of the others are made anew when something about them changed:
    // the keyboard goes to the same person's, or to Add User… when they are
    // gone.
    function keepKeyboard() {
        if (person.login === undefined || (lastSetting !== null && !lastSetting.objectName.startsWith("user-")))
            return;
        const row = findItem(othersList, "user-" + person.login) ?? addRow;
        if (row === lastSetting)
            return;
        lastSetting = row;
        if (![addSheet, personSheet, nameSheet, passwordSheet, deleteAlert, messageAlert].some(over => over.opened))
            row.forceActiveFocus();
    }

    Users {
        id: users

        onChanged: Qt.callLater(page.keepKeyboard)
        onDone: (what, detail) => {
            Person.refresh();
            if (what === "own-password")
                page.tell("Your password was changed.");
            else if (what === "password")
                page.tell(page.person.name + " has a new password. The passwords saved in their keyring still need the old one.");
            else if (what === "delete" && detail !== "")
                page.tell(page.person.name + "\u2019s files are in " + detail + ". Only administrators can open them.");
        }
        onFailed: message => page.tell(message)
    }

    // Who it is, large.
    Column {
        width: parent.width
        spacing: Theme.space.xs

        Avatar {
            objectName: "ownAvatar"

            anchors.horizontalCenter: parent.horizontalCenter
            width: 88
            initials: Person.initials
            picture: Person.picture
        }
        Label {
            objectName: "ownName"

            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            textStyle: Theme.type.title2
            elide: Text.ElideRight
            text: Person.realName
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            textStyle: Theme.type.subheadline
            color: Theme.color.secondaryLabel
            elide: Text.ElideRight
            text: !users.known ? Person.name : Person.name + " \u00b7 " + (users.administrator ? "Administrator" : "Standard")
        }
    }

    GroupedList {
        width: parent.width
        header: "Your Account"
        footer: "The login screen, the lock screen and Settings show your picture and your name."

        ListRow {
            id: pictureRow
            objectName: "item-picture"

            text: "Choose a Picture\u2026"
            accessory: ListRow.Chevron
            enabled: !users.busy
            // The keyboard starts here.
            focus: true
            onClicked: page.openChooser()
            Keys.onReturnPressed: page.openChooser()
            Keys.onEnterPressed: page.openChooser()
        }
        ListRow {
            objectName: "pictureOff"

            function act() {
                pictureRow.forceActiveFocus();
                users.removeOwnPicture();
            }

            text: "Use Initials"
            visible: Person.picture.toString() !== ""
            enabled: !users.busy
            onClicked: act()
            Keys.onReturnPressed: act()
            Keys.onEnterPressed: act()
        }
        ListRow {
            id: nameRow
            objectName: "item-name"

            function act() {
                forceActiveFocus();
                page.askName(-1, Person.realName);
            }

            text: "Name"
            value: Person.realName
            accessory: ListRow.Chevron
            enabled: !users.busy
            onClicked: act()
            Keys.onReturnPressed: act()
            Keys.onEnterPressed: act()
        }
        ListRow {
            id: passwordRow
            objectName: "item-password"

            function act() {
                forceActiveFocus();
                page.askPassword(-1);
            }

            text: "Change Password\u2026"
            accessory: ListRow.Chevron
            enabled: !users.busy
            onClicked: act()
            Keys.onReturnPressed: act()
            Keys.onEnterPressed: act()
        }
        ListRow {
            objectName: "item-passcode"

            function act() {
                page.navigator.open("lock-screen", "passcode");
            }

            text: "Passcode"
            accessory: ListRow.Chevron
            onClicked: act()
            Keys.onReturnPressed: act()
            Keys.onEnterPressed: act()
        }
    }

    GroupedList {
        id: othersList
        objectName: "item-others"

        width: parent.width
        header: "Other Users"
        footer: users.known ? "Each person has their own files and their own desktop. Changing who can use the computer needs an administrator\u2019s password."
                            : "mFruit OS\u2019s system service is not installed, or is too old, so other people cannot be shown."

        Repeater {
            model: users.others

            ListRow {
                id: row

                required property var modelData

                objectName: "user-" + modelData.login
                text: modelData.name
                subtitle: modelData.loggedIn ? "Logged in" : ""
                value: modelData.administrator ? "Administrator" : "Standard"
                accessory: ListRow.Chevron
                enabled: !users.busy
                onClicked: page.openPerson(modelData, row)
                Keys.onReturnPressed: page.openPerson(modelData, row)
                Keys.onEnterPressed: page.openPerson(modelData, row)
            }
        }
        ListRow {
            id: addRow
            objectName: "item-add-user"

            function act() {
                forceActiveFocus();
                addSheet.show();
            }

            text: "Add User\u2026"
            accessory: ListRow.Chevron
            enabled: users.known && !users.busy
            onClicked: act()
            Keys.onReturnPressed: act()
            Keys.onEnterPressed: act()
        }
    }

    overlay: [
        AddUserSheet {
            id: addSheet
            objectName: "addSheet"

            users: users
            onFilledIn: (name, login, password, administrator) => {
                page.giveBackKeyboard();
                users.add(name, login, password, administrator);
            }
            onRejected: page.giveBackKeyboard()
        },
        ChoiceSheet {
            id: personSheet
            objectName: "personSheet"

            onChosen: value => {
                page.giveBackKeyboard();
                page.doToPerson(value);
            }
            onRejected: page.giveBackKeyboard()
        },
        Sheet {
            id: nameSheet
            objectName: "nameSheet"

            property int uid: -1
            readonly property string problem: users.nameProblem(nameField.text)

            title: "Name"
            cancelText: "Cancel"
            doneText: "Save"
            doneEnabled: problem === ""
            detent: nameForm.detentFor(height, 0.5)
            onAccepted: {
                page.giveBackKeyboard();
                if (uid < 0)
                    users.setOwnName(nameField.text);
                else
                    users.setName(uid, nameField.text);
            }
            onRejected: page.giveBackKeyboard()

            FieldsForm {
                id: nameForm

                EntryField {
                    id: nameField
                    objectName: "nameField"

                    width: parent.width
                    placeholderText: "Name"
                    maximumLength: 64
                    onAccepted: nameSheet.accept()
                }
                Label {
                    width: parent.width
                    wrapMode: Text.Wrap
                    textStyle: Theme.type.footnote
                    color: Theme.color.secondaryLabel
                    text: nameField.text !== "" && nameSheet.problem !== "" ? nameSheet.problem
                          : "The name that is shown. The login name and the files stay as they are."
                }
            }
        },
        Sheet {
            id: passwordSheet
            objectName: "passwordSheet"

            property int uid: -1
            readonly property string problem: {
                const fresh = users.passwordProblem(freshField.text);
                return fresh !== "" ? fresh
                       : againField.text !== freshField.text ? "The passwords are not the same." : "";
            }

            function forget() {
                oldField.text = "";
                freshField.text = "";
                againField.text = "";
            }

            title: uid < 0 ? "Change Password" : "New Password"
            cancelText: "Cancel"
            doneText: "Save"
            doneEnabled: problem === "" && (uid >= 0 || oldField.text !== "")
            detent: passwordForm.detentFor(height, 0.5)
            onAccepted: {
                page.giveBackKeyboard();
                if (uid < 0)
                    users.setOwnPassword(oldField.text, freshField.text);
                else
                    users.setPassword(uid, freshField.text);
                forget();
            }
            onRejected: {
                forget();
                page.giveBackKeyboard();
            }

            FieldsForm {
                id: passwordForm

                EntryField {
                    id: oldField
                    objectName: "oldPassword"

                    width: parent.width
                    visible: passwordSheet.uid < 0
                    password: true
                    placeholderText: "The password you have"
                    onAccepted: freshField.forceActiveFocus()
                }
                EntryField {
                    id: freshField
                    objectName: "freshPassword"

                    width: parent.width
                    password: true
                    placeholderText: "New password"
                    onAccepted: againField.forceActiveFocus()
                }
                EntryField {
                    id: againField
                    objectName: "againPassword"

                    width: parent.width
                    password: true
                    placeholderText: "New password again"
                    onAccepted: passwordSheet.accept()
                }
                Label {
                    objectName: "passwordProblem"

                    width: parent.width
                    wrapMode: Text.Wrap
                    textStyle: Theme.type.footnote
                    color: Theme.color.secondaryLabel
                    visible: freshField.text !== "" && text !== ""
                    text: passwordSheet.problem
                }
            }
        },
        Alert {
            id: deleteAlert
            objectName: "deleteAlert"

            title: "Delete " + (page.person.name ?? "") + "?"
            message: "They can no longer use this computer. Their files can stay, for administrators only, or be deleted for good."
            buttons: [{ text: "Keep Their Files", role: "default" }, { text: "Delete Their Files", role: "destructive" },
                      { text: "Cancel", role: "cancel" }]
            onClicked: index => {
                page.giveBackKeyboard();
                if (index < 2)
                    users.remove(page.person.uid, index === 0);
            }
        },
        Alert {
            id: messageAlert
            objectName: "messageAlert"

            title: "Users"
            buttons: [{ text: "OK", role: "default" }]
            onClicked: page.giveBackKeyboard()
            Keys.onEscapePressed: choose(0)
        }
    ]
}
