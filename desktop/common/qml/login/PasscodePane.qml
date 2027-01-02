// Six dots for a passcode, and round number buttons under them for a finger,
// on the login screen and the lock screen:
//
//     PasscodePane { padShown: true; onSubmitted: screen.submit() }
//
// The sixth digit submits. Digits from a keyboard count with and without the
// buttons; without them a line says what to type. text is what was entered
// so far, and clear() empties it, as with a field. Under it all a line goes to
// the password (usePassword), unless passwordOffered is false. hint is what it
// says while nothing is wrong.
//
// gone is how far it has given way to the password field (PasswordField's
// opening), 0 to 1: the dots draw apart and the rest fades. Nothing counts
// while it is not active.
//
// Settings uses it too, for choosing one.
//
// A number counts when the finger comes down, not when it leaves: on a small
// screen it often slips.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import QtQuick.Templates as T
import MFruit

FocusScope {
    id: pane

    readonly property int digits: 6
    property string text: ""
    property bool padShown: true
    // While the passcode is checked the dots stay full, and nothing counts.
    property bool busy: false
    // Faded out, as once it is right; it keeps its place.
    property bool fadedOut: false
    property bool active: true
    property real gone: 0
    // How much height there is for all of it: the buttons follow it.
    property real room: 1000
    property string errorText: ""
    property string hint: padShown ? "" : qsTr("Type your passcode")
    property bool passwordOffered: true

    readonly property real dotsHeight: 14
    readonly property real dotsWidth: digits * dotsHeight + (digits - 1) * Theme.space.md
    readonly property real messageHeight: 20
    readonly property real gap: keySize < 60 ? 8 : 12
    readonly property int keySize: Math.max(44, Math.min(72, Math.floor(
        (room - dotsHeight - messageHeight - (passwordOffered ? Theme.space.touchTarget + Theme.space.xs : 0)
         - 2 * Theme.space.xs - 3 * 8) / 4)))
    property real shakeOffset: 0

    signal submitted
    signal usePassword

    function clear() {
        text = "";
    }

    function enter(digit: string) {
        if (busy || fadedOut || text.length >= digits)
            return;
        errorText = "";
        text += digit;
        if (text.length === digits)
            submitted();
    }

    function erase() {
        if (!busy)
            text = text.slice(0, -1);
    }

    function shake() {
        if (!Theme.reduceMotion)
            shaking.restart();
    }

    implicitWidth: padShown ? 3 * keySize + 2 * 20 : 300
    implicitHeight: column.height
    enabled: active && !fadedOut
    opacity: fadedOut ? 0 : 1

    Accessible.role: Accessible.EditableText
    Accessible.name: qsTr("Passcode")
    Accessible.passwordEdit: true
    Accessible.focusable: true

    Keys.onPressed: event => {
        if (event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))
            return;
        if (event.key === Qt.Key_Backspace)
            erase();
        else if (event.key === Qt.Key_Escape && text !== "")
            clear();
        // Held down, a key is still one digit.
        else if (/^[0-9]$/.test(event.text) && !event.isAutoRepeat)
            enter(event.text);
        else
            return;
        event.accepted = true;
    }

    Behavior on opacity {
        NumberAnimation { duration: Theme.motion.fade }
    }

    SequentialAnimation {
        id: shaking

        NumberAnimation { target: pane; property: "shakeOffset"; to: -12; duration: 50 }
        NumberAnimation { target: pane; property: "shakeOffset"; to: 12; duration: 80 }
        NumberAnimation { target: pane; property: "shakeOffset"; to: -8; duration: 70 }
        NumberAnimation { target: pane; property: "shakeOffset"; to: 6; duration: 60 }
        NumberAnimation { target: pane; property: "shakeOffset"; to: 0; duration: 50 }
    }

    component Key: T.AbstractButton {
        id: key

        property string digit: ""
        property bool erases: false
        signal entered

        objectName: erases ? "passcode erase" : "passcode " + digit
        width: pane.keySize
        height: width
        // The pane keeps the keyboard.
        focusPolicy: Qt.NoFocus
        text: digit
        Accessible.name: erases ? qsTr("Delete") : digit
        Accessible.onPressAction: entered()
        onPressed: entered()

        // No press falls between two of them.
        containmentMask: QtObject {
            function contains(point: point): bool {
                return point.x >= -10 && point.x < key.width + 10
                    && point.y >= -pane.gap / 2 && point.y < key.height + pane.gap / 2;
            }
        }

        background: Rectangle {
            radius: width / 2
            color: key.pressed ? Theme.color.fill : key.erases ? "transparent" : Theme.color.tertiaryFill

            Behavior on color {
                enabled: !key.pressed
                ColorAnimation { duration: Theme.motion.fade }
            }
        }
        contentItem: Item {
            Text {
                anchors.centerIn: parent
                visible: !key.erases
                font.family: Theme.displayFontFamily
                font.pixelSize: Math.round(key.height * 0.42)
                color: Theme.color.label
                text: key.digit
            }
            // As on the on-screen keyboard.
            Shape {
                anchors.centerIn: parent
                width: 24
                height: 24
                visible: key.erases
                preferredRendererType: Shape.CurveRenderer

                ShapePath {
                    strokeColor: Theme.color.label
                    strokeWidth: 2
                    fillColor: "transparent"
                    capStyle: ShapePath.RoundCap
                    joinStyle: ShapePath.RoundJoin

                    PathSvg {
                        path: "M9 5.5 L20.5 5.5 L20.5 18.5 L9 18.5 L3 12 Z M11.5 9.5 L16.5 14.5 M16.5 9.5 L11.5 14.5"
                    }
                }
            }
        }
    }

    Column {
        id: column

        width: parent.width
        spacing: Theme.space.xs

        Row {
            objectName: "passcodeDots"
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.horizontalCenterOffset: pane.shakeOffset
            height: pane.dotsHeight
            spacing: Theme.space.md * (1 + pane.gone)
            opacity: Math.max(0, 1 - 2.5 * pane.gone)

            Repeater {
                model: pane.digits

                Rectangle {
                    required property int index
                    readonly property bool full: pane.busy || index < pane.text.length

                    width: pane.dotsHeight
                    height: width
                    radius: width / 2
                    color: full ? Theme.color.label : "transparent"
                    border.width: 1.5
                    border.color: Theme.color.label
                    opacity: pane.busy ? 0.6 : 1
                }
            }
        }

        Label {
            objectName: "passcodeMessage"
            width: parent.width
            height: pane.messageHeight
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: 9
            opacity: Math.max(0, 1 - 2.5 * pane.gone)
            textStyle: Theme.type.footnote
            color: pane.errorText !== "" ? Theme.color.danger : Theme.color.secondaryLabel
            text: pane.errorText !== "" ? pane.errorText : pane.hint
        }

        Grid {
            objectName: "passcodePad"
            anchors.horizontalCenter: parent.horizontalCenter
            visible: pane.padShown
            opacity: Math.max(0, 1 - 1.6 * pane.gone)
            columns: 3
            columnSpacing: 20
            rowSpacing: pane.gap

            Repeater {
                model: 9

                Key {
                    required property int index

                    digit: String(index + 1)
                    onEntered: pane.enter(digit)
                }
            }
            Item {
                width: pane.keySize
                height: width
            }
            Key {
                digit: "0"
                onEntered: pane.enter(digit)
            }
            Key {
                erases: true
                onEntered: pane.erase()
            }
        }

        LinkButton {
            objectName: "usePassword"
            anchors.horizontalCenter: parent.horizontalCenter
            visible: pane.passwordOffered
            opacity: Math.max(0, 1 - 2.5 * pane.gone)
            enabled: !pane.busy
            text: qsTr("Use Password")
            onClicked: pane.usePassword()
        }
    }
}
