// The Python program that does what was just done here, to copy or to open in
// Thonny.
import QtQuick
import MFruit

Column {
    id: card
    objectName: "programCard"

    required property Bench bench
    property string file: ""
    property string program: ""
    property bool copied: false

    // Open in Thonny was chosen.
    signal opened()

    spacing: Theme.space.xs
    onProgramChanged: copied = false

    Label {
        objectName: "programFile"

        width: parent.width
        leftPadding: Theme.space.md
        rightPadding: Theme.space.md
        textStyle: Theme.type.footnote
        color: Theme.color.secondaryLabel
        elide: Text.ElideMiddle
        text: card.file
        Accessible.name: "Python program " + text
    }

    Rectangle {
        width: parent.width
        height: code.height + 2 * Theme.space.md
        radius: Theme.radius.card
        color: Theme.color.secondaryGroupedBackground

        // Lines that are too long move; they do not break.
        Flickable {
            id: code

            x: Theme.space.md
            y: Theme.space.md
            width: parent.width - 2 * x
            height: text.implicitHeight
            contentWidth: text.implicitWidth
            contentHeight: height
            boundsBehavior: Flickable.StopAtBounds
            flickableDirection: Flickable.HorizontalFlick
            clip: true

            Text {
                id: text
                objectName: "programText"

                color: Theme.color.label
                font.family: "monospace"
                font.pixelSize: 13
                textFormat: Text.PlainText
                text: card.program.replace(/\n+$/, "")
            }
        }
    }

    Row {
        topPadding: Theme.space.xxs
        spacing: Theme.space.sm

        PillButton {
            objectName: "copyButton"

            plain: true
            text: card.copied ? "Copied" : "Copy"
            onClicked: {
                card.bench.copy(card.program);
                card.copied = true;
            }
        }
        PillButton {
            objectName: "thonnyButton"

            text: "Open in Thonny"
            onClicked: card.opened()
        }
    }
}
