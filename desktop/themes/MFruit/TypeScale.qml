// The type scale, in Inter. Titles from 20 pixels up use Inter Display, the
// cut drawn for large sizes; everything smaller uses Inter. Every line height
// is a multiple of 4. Body text is 15 pixels: readable on a desktop screen at
// arm's length and still large enough to touch.
import QtQuick

QtObject {
    id: scale

    required property string textFamily
    required property string displayFamily

    readonly property TextStyle largeTitle: TextStyle {
        name: "largeTitle"
        family: scale.displayFamily
        pixelSize: 32
        lineHeight: 40
        weight: Font.Bold
        emphasizedWeight: Font.ExtraBold
    }
    readonly property TextStyle title1: TextStyle {
        name: "title1"
        family: scale.displayFamily
        pixelSize: 26
        lineHeight: 32
        weight: Font.Bold
        emphasizedWeight: Font.ExtraBold
    }
    readonly property TextStyle title2: TextStyle {
        name: "title2"
        family: scale.displayFamily
        pixelSize: 22
        lineHeight: 28
        weight: Font.DemiBold
        emphasizedWeight: Font.Bold
    }
    readonly property TextStyle title3: TextStyle {
        name: "title3"
        family: scale.displayFamily
        pixelSize: 20
        lineHeight: 24
        weight: Font.DemiBold
        emphasizedWeight: Font.Bold
    }
    readonly property TextStyle headline: TextStyle {
        name: "headline"
        family: scale.textFamily
        pixelSize: 15
        lineHeight: 20
        weight: Font.DemiBold
        emphasizedWeight: Font.Bold
    }
    readonly property TextStyle body: TextStyle {
        name: "body"
        family: scale.textFamily
        pixelSize: 15
        lineHeight: 20
        weight: Font.Normal
        emphasizedWeight: Font.DemiBold
    }
    readonly property TextStyle callout: TextStyle {
        name: "callout"
        family: scale.textFamily
        pixelSize: 14
        lineHeight: 20
        weight: Font.Normal
        emphasizedWeight: Font.DemiBold
    }
    readonly property TextStyle subheadline: TextStyle {
        name: "subheadline"
        family: scale.textFamily
        pixelSize: 13
        lineHeight: 16
        weight: Font.Normal
        emphasizedWeight: Font.DemiBold
    }
    readonly property TextStyle footnote: TextStyle {
        name: "footnote"
        family: scale.textFamily
        pixelSize: 12
        lineHeight: 16
        weight: Font.Normal
        emphasizedWeight: Font.DemiBold
    }
    readonly property TextStyle caption1: TextStyle {
        name: "caption1"
        family: scale.textFamily
        pixelSize: 11
        lineHeight: 16
        weight: Font.Normal
        emphasizedWeight: Font.DemiBold
    }
    readonly property TextStyle caption2: TextStyle {
        name: "caption2"
        family: scale.textFamily
        pixelSize: 11
        lineHeight: 12
        weight: Font.Medium
        emphasizedWeight: Font.Bold
    }

    // Every style, largest first, for galleries and tests.
    readonly property list<TextStyle> all: [largeTitle, title1, title2, title3, headline, body,
        callout, subheadline, footnote, caption1, caption2]
}
