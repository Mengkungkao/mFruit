// The on-screen keyboard of the login screen and the lock screen. The
// desktop's (squeekboard) cannot run there: cage shows one app and nothing
// else, and a locked compositor nothing but the lock screen. This one types into target,
// a text field, which keeps the focus, so a keyboard works as well:
//
//     ScreenKeyboard { target: field; onReturned: submit() }
//
// It has every character of a US keyboard, on three pages: letters, numbers
// and symbols. Shift is for one letter; pressed twice quickly it stays, until
// it is pressed again. Backspace repeats while it is held. A press between
// two keys goes to the nearer one.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes
import QtQuick.Templates as T
import MFruit

Rectangle {
    id: board

    enum Shift { Off, Once, Locked }

    property T.TextField target
    // What Return does here.
    property string returnText: qsTr("Return")
    property int shift: ScreenKeyboard.Off
    property string page: "letters"
    // The keys' size follows the screen's shorter side, for a finger on a
    // small one and no more than it needs on a large one.
    property real shortSide: 1080

    readonly property var pages: ({
        letters: ["qwertyuiop", "asdfghjkl", "zxcvbnm"],
        numbers: ["1234567890", "-/:;()$&@\"", ".,?!'"],
        symbols: ["[]{}#%^*+=", "_\\|~<>`", ".,?!'"]
    })
    readonly property var rows: pages[page]
    readonly property real gap: Theme.space.xxs + 2
    // On the smallest the field above them needs the room as well.
    readonly property real keyHeight: Math.round(Math.max(shortSide < 400 ? 40 : 46, Math.min(56, shortSide * 0.085)))
    readonly property real keyWidth: Math.min((width - 2 * Theme.space.xs - 9 * gap) / 10, keyHeight * 1.6)
    readonly property real rowWidth: 10 * keyWidth + 9 * gap
    readonly property real wideWidth: 1.5 * keyWidth + gap / 2

    // A key has changed the text.
    signal typed
    signal returned
    signal hideRequested

    function put(text) {
        if (target.selectionStart !== target.selectionEnd)
            target.remove(target.selectionStart, target.selectionEnd);
        target.insert(target.cursorPosition, text);
        if (shift === ScreenKeyboard.Once)
            shift = ScreenKeyboard.Off;
        typed();
    }

    function eraseBack() {
        if (target.selectionStart !== target.selectionEnd)
            target.remove(target.selectionStart, target.selectionEnd);
        else if (target.cursorPosition > 0)
            target.remove(target.cursorPosition - 1, target.cursorPosition);
        typed();
    }

    function pressShift() {
        const now = Date.now();
        if (shift === ScreenKeyboard.Once && now - lastShift < 400)
            shift = ScreenKeyboard.Locked;
        else
            shift = shift === ScreenKeyboard.Off ? ScreenKeyboard.Once : ScreenKeyboard.Off;
        lastShift = now;
    }

    property double lastShift: 0

    // As it was first, for the next time.
    function reset() {
        shift = ScreenKeyboard.Off;
        page = "letters";
    }

    implicitHeight: keys.implicitHeight + 2 * Theme.space.sm
    color: Theme.color.secondaryBackground

    // What is pressed beside the keys goes nowhere.
    TapHandler {
    }

    Rectangle {
        width: parent.width
        height: 1
        color: Theme.color.separator
    }

    component Key: T.AbstractButton {
        id: key

        property bool special: false
        property bool lit: false
        property string glyph: ""

        width: board.keyWidth
        height: board.keyHeight
        focusPolicy: Qt.NoFocus
        Accessible.name: text

        // Half the gap on every side is the key's.
        containmentMask: QtObject {
            function contains(point: point): bool {
                const beside = board.gap / 2;
                return point.x >= -beside && point.x < key.width + beside
                    && point.y >= -beside && point.y < key.height + beside;
            }
        }

        background: Rectangle {
            radius: Theme.radius.control
            color: key.lit ? Theme.color.label : key.special ? Theme.color.tertiaryFill : Theme.color.fill

            Rectangle {
                anchors.fill: parent
                radius: parent.radius
                color: Theme.color.highlight
                visible: key.pressed
            }
        }
        contentItem: Item {
            Label {
                anchors.centerIn: parent
                visible: key.glyph === ""
                textStyle: key.special ? Theme.type.callout : Theme.type.title3
                color: key.lit ? Theme.color.background : Theme.color.label
                text: key.text
            }
            // Drawn on a 24-pixel grid, as the theme's Glyphs are.
            Shape {
                anchors.centerIn: parent
                width: 24
                height: 24
                visible: key.glyph !== ""
                preferredRendererType: Shape.CurveRenderer

                ShapePath {
                    strokeColor: key.lit ? Theme.color.background : Theme.color.label
                    strokeWidth: 2
                    fillColor: "transparent"
                    capStyle: ShapePath.RoundCap
                    joinStyle: ShapePath.RoundJoin

                    PathSvg {
                        path: key.glyph
                    }
                }
            }
        }
    }

    component CharacterKey: Key {
        required property string modelData

        objectName: "key " + modelData
        text: board.shift === ScreenKeyboard.Off ? modelData : modelData.toUpperCase()
        onClicked: board.put(text)
    }

    Column {
        id: keys

        anchors.horizontalCenter: parent.horizontalCenter
        y: Theme.space.sm
        spacing: board.gap

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: board.gap

            Repeater {
                model: board.rows[0].split("")

                CharacterKey {
                }
            }
        }

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: board.gap

            Repeater {
                model: board.rows[1].split("")

                CharacterKey {
                }
            }
        }

        Row {
            id: third

            readonly property int count: board.rows[2].length

            anchors.horizontalCenter: parent.horizontalCenter
            spacing: board.gap

            Key {
                objectName: "key shift"
                visible: board.page === "letters"
                width: board.wideWidth
                special: true
                lit: board.shift !== ScreenKeyboard.Off
                text: board.shift === ScreenKeyboard.Locked ? qsTr("Caps Lock") : qsTr("Shift")
                glyph: "M12 4.5 L19.5 12 L15.5 12 L15.5 17 L8.5 17 L8.5 12 L4.5 12 Z"
                       + (board.shift === ScreenKeyboard.Locked ? " M8.5 20.5 L15.5 20.5" : "")
                onClicked: board.pressShift()
            }
            Key {
                objectName: board.page === "numbers" ? "key symbols" : "key numbers"
                visible: board.page !== "letters"
                width: board.wideWidth
                special: true
                text: board.page === "numbers" ? "#+=" : "123"
                Accessible.name: board.page === "numbers" ? qsTr("Symbols") : qsTr("Numbers")
                onClicked: board.page = board.page === "numbers" ? "symbols" : "numbers"
            }

            Repeater {
                model: board.rows[2].split("")

                CharacterKey {
                    width: (board.rowWidth - 2 * board.wideWidth - (third.count + 1) * board.gap) / third.count
                }
            }

            Key {
                objectName: "key backspace"
                width: board.wideWidth
                special: true
                autoRepeat: true
                text: qsTr("Delete")
                glyph: "M9 5.5 L20.5 5.5 L20.5 18.5 L9 18.5 L3 12 Z M11.5 9.5 L16.5 14.5 M16.5 9.5 L11.5 14.5"
                onClicked: board.eraseBack()
            }
        }

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: board.gap

            Key {
                objectName: board.page === "letters" ? "key numbers" : "key letters"
                width: board.wideWidth
                special: true
                text: board.page === "letters" ? "123" : "ABC"
                Accessible.name: board.page === "letters" ? qsTr("Numbers") : qsTr("Letters")
                onClicked: {
                    board.shift = ScreenKeyboard.Off;
                    board.page = board.page === "letters" ? "numbers" : "letters";
                }
            }
            Key {
                objectName: "key hide"
                width: board.wideWidth
                special: true
                text: qsTr("Hide Keyboard")
                glyph: "M5 9 L12 16 L19 9"
                onClicked: board.hideRequested()
            }
            Key {
                objectName: "key space"
                width: board.rowWidth - 4 * board.wideWidth - 3 * board.gap
                text: qsTr("Space")
                contentItem: null
                onClicked: board.put(" ")
            }
            Key {
                id: returnKey

                objectName: "key return"
                width: 2 * board.wideWidth
                text: board.returnText
                background: Rectangle {
                    radius: Theme.radius.control
                    color: returnKey.pressed ? Qt.darker(Theme.color.accent, 1.2) : Theme.color.accent
                }
                contentItem: Label {
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    textStyle: Theme.type.headline
                    color: Theme.color.accentLabel
                    text: returnKey.text
                }
                onClicked: board.returned()
            }
        }
    }
}
