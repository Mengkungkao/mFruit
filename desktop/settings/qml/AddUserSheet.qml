// Asks who is to be added: a name, a login name, which is suggested from it
// until the person types one, a password twice, and whether they administer.
import QtQuick
import MFruit

Sheet {
    id: sheet

    required property Users users
    // The person typed a login name of their own.
    property bool ownLogin: false
    readonly property string problem: {
        const name = sheet.users.nameProblem(nameField.text);
        if (name !== "")
            return name;
        const login = sheet.users.loginProblem(loginField.text);
        if (login !== "")
            return login;
        const password = sheet.users.passwordProblem(passwordField.text);
        if (password !== "")
            return password;
        return againField.text === passwordField.text ? "" : "The passwords are not the same.";
    }

    signal filledIn(string name, string login, string password, bool administrator)

    function show() {
        nameField.text = "";
        loginField.text = "";
        passwordField.text = "";
        againField.text = "";
        administratorRow.checked = false;
        ownLogin = false;
        form.contentY = 0;
        open();
        nameField.forceActiveFocus();
    }

    function forget() {
        passwordField.text = "";
        againField.text = "";
    }

    title: "Add User"
    cancelText: "Cancel"
    doneText: "Add"
    doneEnabled: problem === ""
    detent: form.detentFor(height, 0.6)
    onAccepted: {
        filledIn(nameField.text, loginField.text, passwordField.text, administratorRow.checked);
        forget();
    }
    onRejected: forget()

    FieldsForm {
        id: form

        EntryField {
            id: nameField
            objectName: "newName"

            width: parent.width
            placeholderText: "Name"
            maximumLength: 64
            onTextChanged: {
                if (!sheet.ownLogin)
                    loginField.text = sheet.users.suggestLogin(text);
            }
            onAccepted: loginField.forceActiveFocus()
        }
        EntryField {
            id: loginField
            objectName: "newLogin"

            width: parent.width
            placeholderText: "Login name"
            maximumLength: 32
            onTextEdited: sheet.ownLogin = text !== ""
            onAccepted: passwordField.forceActiveFocus()
        }
        EntryField {
            id: passwordField
            objectName: "newPassword"

            width: parent.width
            password: true
            placeholderText: "Password"
            onAccepted: againField.forceActiveFocus()
        }
        EntryField {
            id: againField
            objectName: "newAgain"

            width: parent.width
            password: true
            placeholderText: "Password again"
            onAccepted: sheet.accept()
        }
        Label {
            objectName: "newProblem"

            width: parent.width
            wrapMode: Text.Wrap
            textStyle: Theme.type.footnote
            color: Theme.color.secondaryLabel
            visible: nameField.text !== "" && text !== ""
            text: sheet.problem
        }
        GroupedList {
            width: parent.width
            footer: "An administrator can install software, change the computer\u2019s settings, and add and delete people."

            ListRow {
                id: administratorRow
                objectName: "newAdministrator"

                text: "Administrator"
                accessory: ListRow.Toggle
            }
        }
    }
}
