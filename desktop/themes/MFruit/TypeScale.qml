// The type scale, in Inter. Titles from 20 pixels up use Inter Display, the
// cut drawn for large sizes; everything smaller uses Inter. Every line height
// is a multiple of 4. Body text is 15 pixels: readable on a desktop screen at
// arm's length and still large enough to touch.
//
// factor makes all of it larger (Theme.textScale), in whole pixels.
import QtQuick

QtObject {
    id: scale

    required property string textFamily
    required property string displayFamily
    property real factor: 1

    function sized(pixels: int): int {
        return Math.round(pixels * factor);
    }
    // Up to the 4-pixel grid: a line that is too low cuts its text.
    function spaced(pixels: int): int {
        return 4 * Math.ceil(pixels * factor / 4 - 0.01);
    }

    readonly property TextStyle largeTitle: TextStyle {
        name: "largeTitle"
        family: scale.displayFamily
        pixelSize: scale.sized(32)
        lineHeight: scale.spaced(40)
        weight: Font.Bold
        emphasizedWeight: Font.ExtraBold
    }
    readonly property TextStyle title1: TextStyle {
        name: "title1"
        family: scale.displayFamily
        pixelSize: scale.sized(26)
        lineHeight: scale.spaced(32)
        weight: Font.Bold
        emphasizedWeight: Font.ExtraBold
    }
    readonly property TextStyle title2: TextStyle {
        name: "title2"
        family: scale.displayFamily
        pixelSize: scale.sized(22)
        lineHeight: scale.spaced(28)
        weight: Font.DemiBold
        emphasizedWeight: Font.Bold
    }
    readonly property TextStyle title3: TextStyle {
        name: "title3"
        family: scale.displayFamily
        pixelSize: scale.sized(20)
        lineHeight: scale.spaced(24)
        weight: Font.DemiBold
        emphasizedWeight: Font.Bold
    }
    readonly property TextStyle headline: TextStyle {
        name: "headline"
        family: scale.textFamily
        pixelSize: scale.sized(15)
        lineHeight: scale.spaced(20)
        weight: Font.DemiBold
        emphasizedWeight: Font.Bold
    }
    readonly property TextStyle body: TextStyle {
        name: "body"
        family: scale.textFamily
        pixelSize: scale.sized(15)
        lineHeight: scale.spaced(20)
        weight: Font.Normal
        emphasizedWeight: Font.DemiBold
    }
    readonly property TextStyle callout: TextStyle {
        name: "callout"
        family: scale.textFamily
        pixelSize: scale.sized(14)
        lineHeight: scale.spaced(20)
        weight: Font.Normal
        emphasizedWeight: Font.DemiBold
    }
    readonly property TextStyle subheadline: TextStyle {
        name: "subheadline"
        family: scale.textFamily
        pixelSize: scale.sized(13)
        lineHeight: scale.spaced(16)
        weight: Font.Normal
        emphasizedWeight: Font.DemiBold
    }
    readonly property TextStyle footnote: TextStyle {
        name: "footnote"
        family: scale.textFamily
        pixelSize: scale.sized(12)
        lineHeight: scale.spaced(16)
        weight: Font.Normal
        emphasizedWeight: Font.DemiBold
    }
    readonly property TextStyle caption1: TextStyle {
        name: "caption1"
        family: scale.textFamily
        pixelSize: scale.sized(11)
        lineHeight: scale.spaced(16)
        weight: Font.Normal
        emphasizedWeight: Font.DemiBold
    }
    readonly property TextStyle caption2: TextStyle {
        name: "caption2"
        family: scale.textFamily
        pixelSize: scale.sized(11)
        lineHeight: scale.spaced(12)
        weight: Font.Medium
        emphasizedWeight: Font.Bold
    }

    // Every style, largest first, for galleries and tests.
    readonly property list<TextStyle> all: [largeTitle, title1, title2, title3, headline, body,
        callout, subheadline, footnote, caption1, caption2]
}
