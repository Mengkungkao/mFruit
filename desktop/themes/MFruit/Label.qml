// Text in one of the type scale's styles, in the palette's label colour.
//
//     Label { textStyle: Theme.type.title2; text: "Bluetooth" }
//     Label { textStyle: Theme.type.footnote; color: Theme.color.secondaryLabel }
//
// Each line is exactly the style's line height, so text sits on the 4-pixel
// grid.
import QtQuick

Text {
    property TextStyle textStyle: Theme.type.body
    // Use the style's emphasized weight, for example for a bold word.
    property bool emphasized: false

    color: Theme.color.label
    font.family: textStyle.family
    font.pixelSize: textStyle.pixelSize
    font.weight: emphasized ? textStyle.emphasizedWeight : textStyle.weight
    font.letterSpacing: textStyle.letterSpacing
    lineHeightMode: Text.FixedHeight
    lineHeight: textStyle.lineHeight
    verticalAlignment: Text.AlignVCenter
}
