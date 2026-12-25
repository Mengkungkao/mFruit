// A name written straight on the wallpaper, under an icon of the home
// screen. On the gradient it is as text is anywhere. On a picture it has a
// soft shadow round it; and on a photo of the person's, which was made for
// neither light nor dark, it is white in both.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Effects
import MFruit

Label {
    id: label

    // What the wallpaper is.
    enum Backing {
        Gradient,
        Drawing,
        Photo
    }

    property int backing: HomeLabel.Gradient
    readonly property bool shadowed: backing !== HomeLabel.Gradient
    // Dark round light text, light round dark text.
    readonly property color shadowColor: backing === HomeLabel.Photo || Theme.dark ? "#000000" : "#ffffff"
    // Qt Quick's software renderer cannot blur: there it is an outline.
    readonly property bool blurs: GraphicsInfo.api !== GraphicsInfo.Unknown && GraphicsInfo.api !== GraphicsInfo.Software

    color: backing === HomeLabel.Photo ? "#ffffff" : Theme.color.label
    textStyle: Theme.type.footnote
    emphasized: backing === HomeLabel.Photo
    horizontalAlignment: Text.AlignHCenter
    elide: Text.ElideRight
    maximumLineCount: 1
    style: shadowed && !blurs ? Text.Outline : Text.Normal
    styleColor: Qt.rgba(shadowColor.r, shadowColor.g, shadowColor.b, 0.5)

    // Drawn once and kept: names seldom change.
    layer.enabled: shadowed && blurs
    layer.effect: MultiEffect {
        shadowEnabled: true
        shadowColor: label.shadowColor
        shadowOpacity: 0.85
        shadowBlur: 1
        shadowVerticalOffset: 1
        blurMax: 6
    }
}
