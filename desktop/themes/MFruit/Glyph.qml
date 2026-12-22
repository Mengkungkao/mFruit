// A small line icon from mFruit OS's own set, drawn on a 24-pixel grid and
// scaled to its size, in any colour:
//
//     Glyph { name: "wifi"; size: 20; color: Theme.color.accent }
//
// names lists them all. They are plain strokes of one weight drawn for this
// module, none taken from another system's icon set. An unknown name draws
// nothing and logs a warning. The icon theme for apps comes with the session.
import QtQuick
import QtQuick.Shapes

Item {
    id: root

    property string name: ""
    property int size: 24
    property color color: Theme.color.label
    // The stroke width on the 24-pixel grid; it grows with size.
    property real weight: 2

    // Each glyph: SVG path data for the lines to stroke and the shapes to
    // fill, on a 24 by 24 grid.
    readonly property var paths: ({
        search: {
            stroke: "M17 10.5 A6.5 6.5 0 1 1 4 10.5 A6.5 6.5 0 1 1 17 10.5 Z M15.3 15.3 L20 20",
            fill: ""
        },
        xmark: {
            stroke: "M6.5 6.5 L17.5 17.5 M17.5 6.5 L6.5 17.5",
            fill: ""
        },
        chevronRight: {
            stroke: "M9 5 L16 12 L9 19",
            fill: ""
        },
        chevronDown: {
            stroke: "M5 9 L12 16 L19 9",
            fill: ""
        },
        checkmark: {
            stroke: "M5 12.5 L10 17.5 L19 7",
            fill: ""
        },
        wifi: {
            stroke: "M9.17 16.17 A4 4 0 0 1 14.83 16.17 M6.34 13.34 A8 8 0 0 1 17.66 13.34 "
                    + "M3.51 10.51 A12 12 0 0 1 20.49 10.51",
            fill: "M13.6 19 A1.6 1.6 0 1 1 10.4 19 A1.6 1.6 0 1 1 13.6 19 Z"
        },
        bluetooth: {
            stroke: "M7 7.5 L17 16.5 L12 21 L12 3 L17 7.5 L7 16.5",
            fill: ""
        },
        moon: {
            stroke: "",
            fill: "M9.62 5.12 A8 8 0 1 0 18.88 14.38 A7 7 0 0 1 9.62 5.12 Z"
        },
        speaker: {
            stroke: "M15.83 9.17 A4 4 0 0 1 15.83 14.83 M18.3 6.7 A7.5 7.5 0 0 1 18.3 17.3",
            fill: "M3.5 9.5 L7.5 9.5 L12.5 5 L12.5 19 L7.5 14.5 L3.5 14.5 Z"
        },
        sun: {
            stroke: "M16 12 A4 4 0 1 1 8 12 A4 4 0 1 1 16 12 Z "
                    + "M19 12 L21.5 12 M16.95 7.05 L18.72 5.28 M12 5 L12 2.5 M7.05 7.05 L5.28 5.28 "
                    + "M5 12 L2.5 12 M7.05 16.95 L5.28 18.72 M12 19 L12 21.5 M16.95 16.95 L18.72 18.72",
            fill: ""
        },
        bell: {
            stroke: "M6 16.5 L6 11 A6 6 0 0 1 18 11 L18 16.5 L19.5 18 L4.5 18 Z M10 20.5 L14 20.5",
            fill: ""
        }
    })
    readonly property var names: Object.keys(paths)
    readonly property var glyph: Object.prototype.hasOwnProperty.call(paths, name) ? paths[name] : null

    onNameChanged: {
        if (name !== "" && glyph === null)
            console.warn("Glyph: no glyph named " + name);
    }

    implicitWidth: size
    implicitHeight: size

    Shape {
        width: 24
        height: 24
        scale: root.size / 24
        transformOrigin: Item.TopLeft
        visible: root.glyph !== null
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: root.color
            strokeWidth: root.glyph && root.glyph.stroke !== "" ? root.weight : -1
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin

            PathSvg {
                path: root.glyph ? root.glyph.stroke : ""
            }
        }
        ShapePath {
            strokeWidth: -1
            fillColor: root.glyph && root.glyph.fill !== "" ? root.color : "transparent"

            PathSvg {
                path: root.glyph ? root.glyph.fill : ""
            }
        }
    }
}
