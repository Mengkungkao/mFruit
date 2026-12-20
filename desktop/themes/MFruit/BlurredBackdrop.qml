// Blurs an item once, normally the wallpaper, and keeps the result as a
// texture for MaterialRect. It does not blur again while the source stays the
// same, so the blur costs nothing per frame: live blur is too slow on a
// Raspberry Pi.
//
//     Image { id: wallpaper; source: "..."; anchors.fill: parent }
//     BlurredBackdrop { id: backdrop; source: wallpaper }
//     MaterialRect { backdrop: backdrop.texture; backdropOffset: Qt.point(x, y) }
//
// It blurs again when the source's size changes or, for an Image, when its
// picture finishes loading. Call refresh() after any other change.
import QtQuick
import QtQuick.Effects

Item {
    id: root

    required property Item source
    property int blurRadius: Theme.material.blurRadius
    property real saturation: Theme.material.saturation
    // The blurred picture, the size of the source: give it to MaterialRect.
    readonly property ShaderEffectSource texture: cache

    function refresh() {
        cache.scheduleUpdate();
    }

    width: source ? source.width : 0
    height: source ? source.height : 0
    visible: false

    onWidthChanged: refresh()
    onHeightChanged: refresh()
    onBlurRadiusChanged: refresh()
    onSaturationChanged: refresh()

    Connections {
        target: root.source
        ignoreUnknownSignals: true

        function onStatusChanged() {
            root.refresh();
        }
    }

    MultiEffect {
        id: blur

        source: root.source
        width: root.width
        height: root.height
        autoPaddingEnabled: false
        blurEnabled: true
        blur: 1
        blurMax: root.blurRadius
        saturation: root.saturation
    }

    ShaderEffectSource {
        id: cache

        sourceItem: blur
        width: root.width
        height: root.height
        live: false
        hideSource: true
        smooth: true
    }
}
