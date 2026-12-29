// A microphone, drawn as MFruit's Glyphs are: a line of one weight on a
// 24-pixel grid, scaled to its size.
import QtQuick
import QtQuick.Shapes
import MFruit

Item {
    id: root

    property int size: 24
    property color color: Theme.color.label

    implicitWidth: size
    implicitHeight: size

    Shape {
        width: 24
        height: 24
        scale: root.size / 24
        transformOrigin: Item.TopLeft
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: root.color
            strokeWidth: 2
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin

            PathSvg {
                path: "M9 6 A3 3 0 0 1 15 6 L15 11 A3 3 0 0 1 9 11 Z M5.5 11 A6.5 6.5 0 0 0 18.5 11 M12 17.5 L12 21 M9 21 L15 21"
            }
        }
    }
}
