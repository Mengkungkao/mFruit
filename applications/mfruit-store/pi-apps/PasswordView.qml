// The password window: which app's script wants to change the computer, a
// field, Cancel and Allow. Enter allows, Escape cancels.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import MFruit

Window {
    id: window

    required property string app
    required property bool installing
    // The last password was wrong.
    required property bool wrong
    required property bool dark
    required property string accent
    property bool answering: false

    signal answered(string password)
    signal cancelled

    function submit() {
        if (field.text === "" || answering)
            return;
        answering = true;
        const password = field.text;
        field.clear();
        answered(password);
    }

    width: 380
    height: content.height + 2 * Theme.space.lg
    minimumWidth: width
    maximumWidth: width
    minimumHeight: height
    maximumHeight: height
    title: "Administrator Password"
    color: Theme.color.groupedBackground
    visible: true
    onClosing: {
        if (!answering)
            cancelled();
    }

    // The desktop's light or dark and its accent.
    Binding {
        target: Theme
        property: "colorScheme"
        value: window.dark ? Qt.ColorScheme.Dark : Qt.ColorScheme.Light
        when: window.accent !== ""
    }
    Binding {
        target: Theme
        property: "accent"
        value: window.accent
        when: window.accent !== ""
    }

    component WindowButton: T.AbstractButton {
        id: button

        property bool plain: false

        width: (content.width - Theme.space.sm) / 2
        height: Theme.space.touchTarget
        focusPolicy: Qt.TabFocus
        opacity: enabled ? 1 : 0.4
        Accessible.role: Accessible.Button
        Accessible.name: text
        Keys.onReturnPressed: click()
        Keys.onEnterPressed: click()

        contentItem: Label {
            textStyle: Theme.type.body
            emphasized: true
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            color: button.plain ? Theme.color.accent : Theme.color.accentLabel
            text: button.text
        }
        background: Rectangle {
            radius: Theme.radius.card
            color: button.plain ? Theme.color.tertiaryFill : Theme.color.accent
            border.width: button.visualFocus ? 2 : 0
            border.color: Theme.color.focusRing
        }
    }

    Column {
        id: content

        x: Theme.space.lg
        y: Theme.space.lg
        width: window.width - 2 * Theme.space.lg
        spacing: Theme.space.md

        Keys.onEscapePressed: window.cancelled()

        Label {
            objectName: "message"

            width: parent.width
            textStyle: Theme.type.body
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: "The script from Pi-Apps that " + (window.installing ? "installs " : "removes ") + window.app
                  + " asks for full control of this computer. Enter your password to "
                  + (window.installing ? "install it." : "remove it.")
        }
        T.TextField {
            id: field
            objectName: "field"

            width: parent.width
            height: Theme.space.touchTarget
            leftPadding: Theme.space.md
            rightPadding: Theme.space.md
            focus: true
            color: Theme.color.label
            selectionColor: Theme.color.selection
            selectedTextColor: Theme.color.label
            verticalAlignment: TextInput.AlignVCenter
            font: Theme.type.body.font
            echoMode: TextInput.Password
            passwordCharacter: "\u2022"
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
            Accessible.name: "Password"
            Accessible.passwordEdit: true
            Keys.onReturnPressed: window.submit()
            Keys.onEnterPressed: window.submit()

            background: Rectangle {
                radius: Theme.radius.card
                color: Theme.color.tertiaryFill
                border.width: field.activeFocus ? 2 : 0
                border.color: Theme.color.focusRing

                // Templates draw no placeholder: this is it.
                Label {
                    x: field.leftPadding
                    anchors.verticalCenter: parent.verticalCenter
                    visible: field.text === "" && field.preeditText === ""
                    textStyle: Theme.type.body
                    color: Theme.color.placeholder
                    text: "Password"
                }
            }
        }
        Label {
            objectName: "again"

            width: parent.width
            visible: window.wrong
            textStyle: Theme.type.footnote
            color: Theme.color.danger
            wrapMode: Text.Wrap
            text: "That password was not right. Try again."
            Accessible.role: Accessible.AlertMessage
        }
        Row {
            spacing: Theme.space.sm

            WindowButton {
                objectName: "cancel"
                plain: true
                text: "Cancel"
                onClicked: window.cancelled()
            }
            WindowButton {
                objectName: "allow"
                enabled: field.text !== ""
                text: "Allow"
                onClicked: window.submit()
            }
        }
    }
}
