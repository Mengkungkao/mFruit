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
// texture provider such as an Image (fillItem), stretched to the outline.
// The software renderer draws no fillItem; the OpenGL one, as on a Raspberry
// Pi, does.
import QtQuick
import QtQuick.Shapes

Shape {
    id: root

    property real radius: Math.min(width, height) * Theme.radius.iconRatio
    property color color: "transparent"
    property ShapeGradient gradient: null
    property Item fillItem: null
    property color borderColor: "transparent"
    property real borderWidth: 0
    // The closed outline the path follows, in the item's coordinates.
    readonly property var points: outline(width, height, radius)

    // The outline: 13 points on each corner and straight lines between.
    function outline(w, h, r) {
        const steps = 12;
        const e = Math.min(1.5287 * r, w / 2, h / 2);
        if (!(e > 0))
            return [Qt.point(0, 0), Qt.point(w, 0), Qt.point(w, h), Qt.point(0, h), Qt.point(0, 0)];
        const corner = Math.min(r, e / 1.5287);
        // The superellipse exponent that puts the corner's 45-degree point
        // where a circular corner of this radius has it:
        // e (1 - 2^(-1/n)) = corner (1 - 1/sqrt(2)).
        const n = Math.LN2 / -Math.log(1 - corner * (1 - Math.SQRT1_2) / e);
        const c = [];
        const s = [];
        for (let k = 0; k <= steps; k++) {
            const t = k / steps * Math.PI / 2;
            c.push(Math.pow(Math.cos(t), 2 / n));
            s.push(Math.pow(Math.sin(t), 2 / n));
        }
        const p = [];
        for (let k = 0; k <= steps; k++)
            p.push(Qt.point(e - e * c[k], e - e * s[k]));
        for (let k = 0; k <= steps; k++)
            p.push(Qt.point(w - e + e * s[k], e - e * c[k]));
        for (let k = 0; k <= steps; k++)
            p.push(Qt.point(w - e + e * c[k], h - e + e * s[k]));
        for (let k = 0; k <= steps; k++)
            p.push(Qt.point(e - e * s[k], h - e + e * c[k]));
        p.push(p[0]);
        return p;
    }

    preferredRendererType: Shape.CurveRenderer

    ShapePath {
        fillColor: root.color
        fillGradient: root.gradient
        fillItem: root.fillItem
        // fillItem is laid out in its own pixels; stretch it to the outline.
        fillTransform: root.fillItem && root.fillItem.width > 0 && root.fillItem.height > 0
            ? PlanarTransform.fromScale(root.width / root.fillItem.width, root.height / root.fillItem.height)
            : PlanarTransform.fromScale(1, 1)
        strokeColor: root.borderColor
        strokeWidth: root.borderWidth > 0 ? root.borderWidth : -1

        PathPolyline {
            path: root.points
        }
    }
}
