// One translucent material: the colour laid over the blurred wallpaper, the
// colour used where there is no blurred wallpaper under the surface, and the
// hairline around its edge. MaterialRect draws it.
import QtQuick

QtObject {
    required property string name
    // Over the cached, blurred wallpaper.
    required property color tint
    // Over anything else: live blur is too slow on a Raspberry Pi, so a
    // surface over an app gets this almost opaque colour instead.
    required property color fallback
    // A 1-pixel line inside the edge that lifts the surface off what is under it.
    required property color border
}
