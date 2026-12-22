// A field to search with: a magnifier, the placeholder "Search" and, once
// something is typed, a button that clears it.
//
//     SearchField { width: 320; onTextChanged: results.filter(text) }
//
// It is a Qt Quick Templates TextField: text, accepted (Enter), selection
// and input methods all work. Escape clears it.
import QtQuick
import QtQuick.Templates as T

T.TextField {
    id: field

    implicitWidth: 280
    implicitHeight: 36
    leftPadding: Theme.space.xs + 20 + Theme.space.xs
    rightPadding: text !== "" ? 36 : Theme.space.sm
    placeholderText: "Search"
    placeholderTextColor: Theme.color.placeholder
    color: Theme.color.label
    selectionColor: Theme.color.selection
    selectedTextColor: Theme.color.label
    verticalAlignment: TextInput.AlignVCenter
    font: Theme.type.body.font
    opacity: enabled ? 1 : 0.4

    Keys.onEscapePressed: clear()

    background: Rectangle {
        radius: Theme.radius.control + 2
        color: Theme.color.tertiaryFill
        border.width: field.activeFocus ? 2 : 0
        border.color: Theme.color.focusRing

        Glyph {
            x: Theme.space.xs
            anchors.verticalCenter: parent.verticalCenter
            name: "search"
            size: 20
            color: Theme.color.secondaryLabel
        }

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

    // Above the text, which would take the taps.
    Item {
        id: clearButton
        objectName: "clearButton"

        anchors.right: parent.right
        width: 36
        height: parent.height
        z: 1
        visible: field.text !== ""

        Rectangle {
            anchors.centerIn: parent
            width: 18
            height: 18
            radius: Theme.radius.pill
            color: Theme.color.tertiaryLabel

            Glyph {
                anchors.centerIn: parent
                name: "xmark"
                size: 12
                weight: 3
                color: Theme.color.background
            }
        }
        TapHandler {
            onTapped: {
                field.clear();
                field.forceActiveFocus();
            }
        }
    }
}
