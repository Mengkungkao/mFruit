// A field to type a name or a password into, on a sheet: a rounded fill,
// a ring while it has the keyboard. With password true it shows dots and
// keeps what is typed out of the input method's memory.
import QtQuick
import QtQuick.Templates as T
import MFruit

T.TextField {
    id: field

    property bool password: false

    implicitWidth: 280
    implicitHeight: Theme.space.touchTarget
    leftPadding: Theme.space.md
    rightPadding: Theme.space.md
    color: Theme.color.label
    placeholderTextColor: Theme.color.placeholder
    selectionColor: Theme.color.selection
    selectedTextColor: Theme.color.label
    verticalAlignment: TextInput.AlignVCenter
    font: Theme.type.body.font
    echoMode: password ? TextInput.Password : TextInput.Normal
    passwordCharacter: "\u2022"
    inputMethodHints: password ? Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                               : Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
    opacity: enabled ? 1 : 0.4

    Accessible.role: Accessible.EditableText
    Accessible.name: placeholderText
    Accessible.passwordEdit: password

    background: Rectangle {
        radius: Theme.radius.control + 2
        color: Theme.color.tertiaryFill
        border.width: field.activeFocus ? 2 : 0
        border.color: Theme.color.focusRing

        // Templates draw no placeholder: this is it.
        Label {
            objectName: "placeholder"
            x: field.leftPadding
            width: parent.width - field.leftPadding - field.rightPadding
            anchors.verticalCenter: parent.verticalCenter
            visible: field.text === "" && field.preeditText === ""
            textStyle: Theme.type.body
            color: field.placeholderTextColor
            elide: Text.ElideRight
            text: field.placeholderText
        }
    }
}
