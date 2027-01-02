// An icon of Control Centre: one of MFruit's Glyphs by its name (glyph), or
// one of the few that only Control Centre has (drawing), drawn as those are:
// a line of one weight on a 24-pixel grid, scaled to its size.
//
//     CentreIcon { glyph: "wifi" }
//     CentreIcon { drawing: "power" }
import QtQuick
import QtQuick.Shapes
import MFruit

Item {
    id: root

    property string glyph: ""
    // "power", "restart", "logOut" or "rest".
    property string drawing: ""
    property int size: 24
    property color color: Theme.color.label

    readonly property var drawings: ({
        power: "M12 3.5 L12 11.5 M7.3 6.6 A7.8 7.8 0 1 0 16.7 6.6",
        restart: "M19.5 12 A7.5 7.5 0 1 1 17.3 6.7 M17.6 3 L17.6 7 L13.6 7",
        // Out of a door.
        logOut: "M10 4.5 L5.5 4.5 L5.5 19.5 L10 19.5 M10 12 L20 12 M16 8 L20 12 L16 16",
        // A screen that is off.
        rest: "M4.5 4.5 L19.5 4.5 A1.5 1.5 0 0 1 21 6 L21 15 A1.5 1.5 0 0 1 19.5 16.5 L4.5 16.5 "
              + "A1.5 1.5 0 0 1 3 15 L3 6 A1.5 1.5 0 0 1 4.5 4.5 Z M12 16.5 L12 20 M8 20 L16 20 M4 20.5 L20 3.5"
    })

    implicitWidth: size
    implicitHeight: size

    Glyph {
        visible: root.glyph !== ""
        name: root.glyph
        size: root.size
        color: root.color
    }
    Shape {
        width: 24
        height: 24
        scale: root.size / 24
        transformOrigin: Item.TopLeft
        visible: root.drawing !== ""
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: root.color
            strokeWidth: 2
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin

            PathSvg {
                path: root.drawings[root.drawing] ?? ""
            }
        }
    }
}
