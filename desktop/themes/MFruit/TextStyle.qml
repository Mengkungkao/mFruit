// One text style of the type scale: a family, a size in pixels, a line
// height on the 4-pixel grid, a weight and the letter spacing for that size.
// Label applies it; a plain Text can use `font: Theme.type.body.font` and
// `lineHeight: Theme.type.body.lineHeight` with `lineHeightMode: Text.FixedHeight`.
import QtQuick

QtObject {
    required property string name
    required property string family
    required property int pixelSize
    required property int lineHeight
    required property int weight
    // The weight of the emphasized form, for example a bold word in body text.
    required property int emphasizedWeight
    // Extra space between letters, in pixels. Inter is drawn for text sizes,
    // so larger text is set tighter and smaller text looser: this follows
    // Inter's own "dynamic metrics" formula for the text family,
    // tracking = -0.0223 + 0.185 * e^(-0.1745 * size) em. Inter Display is
    // already drawn tight, so it gets half of that.
    readonly property real letterSpacing: {
        const tracking = -0.0223 + 0.185 * Math.exp(-0.1745 * pixelSize);
        const em = family.indexOf("Display") >= 0 ? tracking / 2 : tracking;
        return Math.round(em * pixelSize * 100) / 100;
    }
    readonly property font font: Qt.font({
        family: family,
        pixelSize: pixelSize,
        weight: weight,
        letterSpacing: letterSpacing
    })
}
