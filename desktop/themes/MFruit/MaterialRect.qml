// A rounded surface made of one of the materials. Over a BlurredBackdrop it
// shows the part of the blurred picture under it, with the material's tint on
// top; with no backdrop it uses the material's almost opaque fallback colour.
//
//     MaterialRect {
//         material: Theme.material.thin
//         backdrop: backdrop.texture
//         // Where this rectangle is, in the backdrop's coordinates.
//         backdropOffset: Qt.point(x, y)
//     }
//
// The rectangle does not track its own position: set backdropOffset again
// when it moves.
import QtQuick
import QtQuick.Shapes

Item {
    id: root

    property MaterialStyle material: Theme.material.regular
    property Item backdrop: null
    property point backdropOffset: Qt.point(0, 0)
    property real radius: Theme.radius.card
    // Qt Quick's software renderer cannot fill a shape with an item (it would
    // fill it white): there the material always uses its fallback colour.
    readonly property bool hasBackdrop: backdrop !== null && GraphicsInfo.api !== GraphicsInfo.Software

    Shape {
        anchors.fill: parent
        visible: root.hasBackdrop
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeWidth: -1
            fillItem: root.backdrop
            fillTransform: PlanarTransform.fromTranslate(-root.backdropOffset.x, -root.backdropOffset.y)

            PathRectangle {
                width: root.width
                height: root.height
                radius: root.radius
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: root.radius
        color: root.hasBackdrop ? root.material.tint : root.material.fallback
        border.width: 1
        border.color: root.material.border
    }
}
