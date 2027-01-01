// The password field of the login screen and the lock screen: dots instead of
// letters, and a round button at its end that submits it, as Enter does.
//
//     PasswordField { onSubmitted: screen.submit() }
//
// On a small screen the button is about 3 mm across, so a finger presses it
// beside it too: from the end of the text to a little past the field.
//
// busy dims it while the password is checked, and turns an indicator in the
// button, from the press on. revealed shows the text,
// for a question that is not secret (a one-time code, a user name).
// fadedOut hides it and keeps its place.
import QtQuick
import QtQuick.Templates as T
import MFruit

T.TextField {
    id: field

    property bool busy: false
    property bool revealed: false
    // What the round button does, for screen readers.
    property string submitText: qsTr("Log in")
    // Faded out, as once the password is right; it keeps its place.
    property bool fadedOut: false

    signal submitted

    implicitWidth: 300
    implicitHeight: Theme.space.touchTarget
    leftPadding: Theme.space.md
    rightPadding: Theme.space.touchTarget
    placeholderText: qsTr("Password")
    placeholderTextColor: Theme.color.placeholder
    color: Theme.color.label
    selectionColor: Theme.color.selection
    selectedTextColor: Theme.color.label
    verticalAlignment: TextInput.AlignVCenter
    font: Theme.type.body.font
    echoMode: revealed ? TextInput.Normal : TextInput.Password
    passwordCharacter: "\u2022"
    inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
    enabled: !busy
    opacity: fadedOut ? 0 : busy ? 0.6 : 1

    Accessible.name: placeholderText
    Accessible.passwordEdit: !revealed

    onAccepted: submitted()

    Behavior on opacity {
        NumberAnimation { duration: Theme.motion.fade }
    }

    background: Rectangle {
        radius: height / 2
        color: Theme.color.tertiaryFill
        border.width: field.activeFocus ? 2 : 1
        border.color: field.activeFocus ? Theme.color.focusRing : Theme.color.separator

        Label {
            x: field.leftPadding
            width: parent.width - field.leftPadding - field.rightPadding
            anchors.verticalCenter: parent.verticalCenter
            visible: field.text === "" && !field.preeditText
            elide: Text.ElideRight
            color: field.placeholderTextColor
            text: field.placeholderText
        }
    }

    T.AbstractButton {
        id: go

        objectName: "submitButton"
        anchors.right: parent.right
        anchors.rightMargin: Theme.space.xxs + 2
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.space.touchTarget - 2 * (Theme.space.xxs + 2)
        height: width
        focusPolicy: Qt.NoFocus
        enabled: field.enabled
        z: 1
        Accessible.name: field.submitText

        onClicked: field.submitted()

        // Where a press, and the finger's leaving, count as on it.
        containmentMask: QtObject {
            function contains(point: point): bool {
                const beside = Theme.space.md;
                return point.x >= -beside && point.x <= go.width + 2 * beside
                    && point.y >= -beside && point.y <= go.height + beside;
            }
        }

        background: Rectangle {
            radius: height / 2
            color: go.pressed ? Qt.darker(Theme.color.accent, 1.2) : Theme.color.accent
        }

        contentItem: Item {
            Glyph {
                anchors.centerIn: parent
                visible: !field.busy
                name: "chevronRight"
                size: 20
                weight: 2.5
                color: Theme.color.accentLabel
            }
            ActivityIndicator {
                objectName: "checking"
                anchors.centerIn: parent
                size: 20
                color: Theme.color.accentLabel
                visible: field.busy
                running: field.busy
            }
        }
    }
}
