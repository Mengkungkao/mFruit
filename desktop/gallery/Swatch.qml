// One colour token: a sample, its name and value, and for colours meant for
// text, its contrast on the two main backgrounds.
import QtQuick
import MFruit
import "tokens.js" as Tokens

Rectangle {
    id: swatch

    required property string name
    // surface, text, fill, line, accent or overlay: how to show it.
    required property string kind
    readonly property color value: Theme.color[name]
    readonly property bool showsContrast: kind === "text" || name === "accentLabel"
    readonly property color contrastBase: name === "accentLabel" ? Theme.color.accent : Theme.color.background

    width: 200
    height: 132
    radius: Theme.radius.card
    color: Theme.color.secondaryGroupedBackground

    Rectangle {
        id: sample

        x: Theme.space.xs
        y: Theme.space.xs
        width: parent.width - 2 * Theme.space.xs
        height: 64
        radius: Theme.radius.sm
        clip: true
        color: {
            switch (swatch.kind) {
            case "surface":
            case "fill":
                return swatch.value;
            case "accent":
                return Theme.color.accent;
            default:
                return Theme.color.background;
            }
        }
        border.width: 1
        border.color: Theme.color.separator

        // Overlays: over half background, half label colour.
        Rectangle {
            visible: swatch.kind === "overlay"
            x: parent.width / 2
            width: parent.width / 2
            height: parent.height
            color: Theme.color.label
        }
        Rectangle {
            visible: swatch.kind === "overlay"
            anchors.fill: parent
            color: swatch.value
        }
        // Separators: a hairline across a row.
        Rectangle {
            visible: swatch.kind === "line"
            x: Theme.space.md
            y: parent.height / 2
            width: parent.width - Theme.space.md
            height: 1
            color: swatch.value
        }
        Label {
            visible: swatch.kind === "text" || swatch.kind === "accent"
            anchors.centerIn: parent
            textStyle: Theme.type.title2
            color: swatch.kind === "accent" ? Theme.color.accentLabel : swatch.value
            text: swatch.name === "accent" ? "Button" : "Aa"
        }
    }

    Column {
        x: Theme.space.sm
        anchors.top: sample.bottom
        anchors.topMargin: Theme.space.xs
        width: parent.width - 2 * Theme.space.sm

        Label {
            width: parent.width
            textStyle: Theme.type.footnote
            emphasized: true
            // The longest names shrink a little rather than lose their end.
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: 10
            text: swatch.name
        }
        Label {
            textStyle: Theme.type.caption1
            color: Theme.color.secondaryLabel
            text: Tokens.hex(swatch.value) + (swatch.showsContrast
                  ? "  " + Tokens.contrast(swatch.value, swatch.contrastBase).toFixed(1) + ":1"
                  : "")
        }
    }
}
