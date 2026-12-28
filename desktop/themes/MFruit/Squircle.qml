// A rounded rectangle with continuous corners: each corner is a quarter of a
// superellipse, which meets the straight sides without a jump in curvature,
// so the outline flows into the corner instead of bending at a point as a
// circular corner does. AppIcon uses it; anything else can too.
//
//     Squircle { width: 60; height: 60; color: Theme.color.orange }
//
// radius is the corner of the plain rounded rectangle it stands for: the
// corner passes through the same point at 45 degrees, but starts further
// along each side, 1.53 times the radius. A radius too large for the size
// makes the whole outline one superellipse.
//
// It fills with a colour, a gradient (a QtQuick.Shapes LinearGradient) or a
// texture provider such as an Image (fillItem), scaled to cover the outline
// and centred, as Image.PreserveAspectCrop would.
// The software renderer draws no fillItem; the OpenGL one, as on a Raspberry
// Pi, does.
import QtQuick
import QtQuick.Shapes
import "outlines.js" as Outlines

Shape {
    id: root

    property real radius: Math.min(width, height) * Theme.radius.iconRatio
    property color color: "transparent"
    property ShapeGradient gradient: null
    property Item fillItem: null
    property color borderColor: "transparent"
    property real borderWidth: 0
    // The closed outline the path follows, in the item's coordinates.
    readonly property var points: Outlines.squircle(width, height, radius)

    // A fill item is drawn one texture pixel to one unit, whatever the
    // item's own size: an Image's texture is its implicit size (sourceSize
    // makes it bigger than the item), anything else's is its size. Scale it
    // to cover the outline, keeping its shape, and centre it.
    readonly property size fillTextureSize: !fillItem ? Qt.size(0, 0)
        : fillItem.implicitWidth > 0 && fillItem.implicitHeight > 0
          ? Qt.size(fillItem.implicitWidth, fillItem.implicitHeight)
          : Qt.size(fillItem.width, fillItem.height)
    readonly property matrix4x4 fillCover: coverTransform(width, height, fillTextureSize.width, fillTextureSize.height)

    function coverTransform(w, h, tw, th) {
        if (!(tw > 0 && th > 0))
            return PlanarTransform.identity();
        const s = Math.max(w / tw, h / th);
        return PlanarTransform.fromTranslate((w - tw * s) / 2, (h - th * s) / 2)
            .times(PlanarTransform.fromScale(s, s));
    }

    preferredRendererType: Shape.CurveRenderer

    ShapePath {
        fillColor: root.color
        fillGradient: root.gradient
        fillItem: root.fillItem
        fillTransform: root.fillCover
        strokeColor: root.borderColor
        strokeWidth: root.borderWidth > 0 ? root.borderWidth : -1

        PathPolyline {
            path: root.points
        }
    }
}
