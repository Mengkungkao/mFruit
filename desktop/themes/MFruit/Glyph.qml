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
        // Back, in a navigation bar.
        chevronLeft: {
            stroke: "M15 5 L8 12 L15 19",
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
        },
        // The bell with a line through it: notifications held back (Do Not
        // Disturb).
        bellSlash: {
            stroke: "M6 16.5 L6 11 A6 6 0 0 1 18 11 L18 16.5 L19.5 18 L4.5 18 Z M10 20.5 L14 20.5 M3.5 3.5 L20.5 20.5",
            fill: ""
        },
        // Wi-Fi with one or two of its three arcs, for a weaker signal: the
        // status bar draws them over a faint full wifi.
        wifi1: {
            stroke: "M9.17 16.17 A4 4 0 0 1 14.83 16.17",
            fill: "M13.6 19 A1.6 1.6 0 1 1 10.4 19 A1.6 1.6 0 1 1 13.6 19 Z"
        },
        wifi2: {
            stroke: "M9.17 16.17 A4 4 0 0 1 14.83 16.17 M6.34 13.34 A8 8 0 0 1 17.66 13.34",
            fill: "M13.6 19 A1.6 1.6 0 1 1 10.4 19 A1.6 1.6 0 1 1 13.6 19 Z"
        },
        // A network socket, for a wired connection.
        ethernet: {
            stroke: "M4.5 8.5 L19.5 8.5 L19.5 18.5 L4.5 18.5 Z M9 8.5 L9 5.5 L15 5.5 L15 8.5 "
                    + "M8.5 18.5 L8.5 15 M11 18.5 L11 15 M13 18.5 L13 15 M15.5 18.5 L15.5 15",
            fill: ""
        },
        speakerLow: {
            stroke: "M15.83 9.17 A4 4 0 0 1 15.83 14.83",
            fill: "M3.5 9.5 L7.5 9.5 L12.5 5 L12.5 19 L7.5 14.5 L3.5 14.5 Z"
        },
        speakerSlash: {
            stroke: "M16 9.5 L21 14.5 M21 9.5 L16 14.5",
            fill: "M3.5 9.5 L7.5 9.5 L12.5 5 L12.5 19 L7.5 14.5 L3.5 14.5 Z"
        },
        // An empty battery: whoever uses it draws the charge inside, in the
        // box from (4, 9) to (18, 15) on the 24-pixel grid.
        battery: {
            stroke: "M3.5 7 L18.5 7 A1.5 1.5 0 0 1 20 8.5 L20 15.5 A1.5 1.5 0 0 1 18.5 17 L3.5 17 "
                    + "A1.5 1.5 0 0 1 2 15.5 L2 8.5 A1.5 1.5 0 0 1 3.5 7 Z",
            fill: "M21.5 10 L23 10 L23 14 L21.5 14 Z"
        },
        bolt: {
            stroke: "",
            fill: "M13.5 2.5 L5 13.5 L11 13.5 L10 21.5 L19 10 L13 10 Z"
        },
        // A keyboard: a row of keys, and a space bar between two more.
        keyboard: {
            stroke: "M4.5 6 L19.5 6 A2 2 0 0 1 21.5 8 L21.5 16 A2 2 0 0 1 19.5 18 L4.5 18 A2 2 0 0 1 2.5 16 L2.5 8 "
                    + "A2 2 0 0 1 4.5 6 Z M5.85 10 L6.15 10 M8.85 10 L9.15 10 M11.85 10 L12.15 10 M14.85 10 L15.15 10 "
                    + "M17.85 10 L18.15 10 M5.85 14 L6.15 14 M9 14 L15 14 M17.85 14 L18.15 14",
            fill: ""
        },
        // Two switches, one on and one off: Control Centre.
        switches: {
            stroke: "M6 4.5 L18 4.5 A3 3 0 0 1 18 10.5 L6 10.5 A3 3 0 0 1 6 4.5 Z "
                    + "M6 13.5 L18 13.5 A3 3 0 0 1 18 19.5 L6 19.5 A3 3 0 0 1 6 13.5 Z",
            fill: "M16 7.5 A2 2 0 1 1 20 7.5 A2 2 0 1 1 16 7.5 Z "
                  + "M4 16.5 A2 2 0 1 1 8 16.5 A2 2 0 1 1 4 16.5 Z"
        },
        // A screen on a stand.
        display: {
            stroke: "M4.5 4.5 L19.5 4.5 A1.5 1.5 0 0 1 21 6 L21 15 A1.5 1.5 0 0 1 19.5 16.5 L4.5 16.5 "
                    + "A1.5 1.5 0 0 1 3 15 L3 6 A1.5 1.5 0 0 1 4.5 4.5 Z M12 16.5 L12 20 M8 20 L16 20",
            fill: ""
        },
        // A circle half light, half dark: light and dark appearance.
        appearance: {
            stroke: "M20.5 12 A8.5 8.5 0 1 1 3.5 12 A8.5 8.5 0 1 1 20.5 12 Z",
            fill: "M12 3.5 A8.5 8.5 0 0 1 12 20.5 Z"
        },
        clock: {
            stroke: "M20.5 12 A8.5 8.5 0 1 1 3.5 12 A8.5 8.5 0 1 1 20.5 12 Z M12 7 L12 12 L15.5 14",
            fill: ""
        },
        // A chip with its pins, for the computer's own hardware.
        chip: {
            stroke: "M8.5 7 L15.5 7 A1.5 1.5 0 0 1 17 8.5 L17 15.5 A1.5 1.5 0 0 1 15.5 17 L8.5 17 "
                    + "A1.5 1.5 0 0 1 7 15.5 L7 8.5 A1.5 1.5 0 0 1 8.5 7 Z "
                    + "M10 7 L10 4 M14 7 L14 4 M10 17 L10 20 M14 17 L14 20 "
                    + "M7 10 L4 10 M7 14 L4 14 M17 10 L20 10 M17 14 L20 14",
            fill: "M10.5 10.5 L13.5 10.5 L13.5 13.5 L10.5 13.5 Z"
        },
        // Two arrows round a circle: updating.
        update: {
            stroke: "M4.5 12 A7.5 7.5 0 0 1 17.3 6.7 M13.7 6.7 L17.3 6.7 L17.3 3.1 "
                    + "M19.5 12 A7.5 7.5 0 0 1 6.7 17.3 M10.3 17.3 L6.7 17.3 L6.7 20.9",
            fill: ""
        },
        info: {
            stroke: "M20.5 12 A8.5 8.5 0 1 1 3.5 12 A8.5 8.5 0 1 1 20.5 12 Z M12 11 L12 16.5",
            fill: "M13.25 7.75 A1.25 1.25 0 1 1 10.75 7.75 A1.25 1.25 0 1 1 13.25 7.75 Z"
        },
        // A padlock: a network or a thing that needs a password.
        lock: {
            stroke: "M8.5 11 L8.5 8 A3.5 3.5 0 0 1 15.5 8 L15.5 11",
            fill: "M7.5 10.5 L16.5 10.5 A1.5 1.5 0 0 1 18 12 L18 19 A1.5 1.5 0 0 1 16.5 20.5 L7.5 20.5 "
                  + "A1.5 1.5 0 0 1 6 19 L6 12 A1.5 1.5 0 0 1 7.5 10.5 Z"
        },
        // Four apps.
        grid: {
            stroke: "M4.5 4.5 L10 4.5 L10 10 L4.5 10 Z M14 4.5 L19.5 4.5 L19.5 10 L14 10 Z "
                    + "M4.5 14 L10 14 L10 19.5 L4.5 19.5 Z M14 14 L19.5 14 L19.5 19.5 L14 19.5 Z",
            fill: ""
        },
        // Things of different kinds.
        shapes: {
            stroke: "M12 3.5 L16 10 L8 10 Z M10.5 17 A3.25 3.25 0 1 1 4 17 A3.25 3.25 0 1 1 10.5 17 Z "
                    + "M14 14 L20 14 L20 20 L14 20 Z",
            fill: ""
        },
        checkCircle: {
            stroke: "M20.5 12 A8.5 8.5 0 1 1 3.5 12 A8.5 8.5 0 1 1 20.5 12 Z M8.2 12.4 L11 15.2 L16 9.4",
            fill: ""
        },
        star: {
            stroke: "M12 3.7 L14.29 9.54 L20.56 9.92 L15.71 13.91 L17.29 19.98 L12 16.6 L6.71 19.98 L8.29 13.91 "
                    + "L3.44 9.92 L9.71 9.54 Z",
            fill: ""
        },
        // A person with arms held out: accessibility.
        person: {
            stroke: "M4.5 9 L9.6 10.3 L14.4 10.3 L19.5 9 M9.6 10.3 L9.6 14.4 L7.6 20.5 M14.4 10.3 L14.4 14.4 "
                    + "L16.4 20.5 M9.6 14.4 L14.4 14.4",
            fill: "M14.1 5.2 A2.1 2.1 0 1 1 9.9 5.2 A2.1 2.1 0 1 1 14.1 5.2 Z"
        },
        // A gear with eight teeth: settings of every kind.
        gear: {
            stroke: "M10.16 5.35 L10.56 2.91 L13.44 2.91 L13.84 5.35 L15.4 5.99 L17.41 4.56 L19.44 6.59 L18.01 8.6 "
                    + "L18.65 10.16 L21.09 10.56 L21.09 13.44 L18.65 13.84 L18.01 15.4 L19.44 17.41 L17.41 19.44 "
                    + "L15.4 18.01 L13.84 18.65 L13.44 21.09 L10.56 21.09 L10.16 18.65 L8.6 18.01 L6.59 19.44 "
                    + "L4.56 17.41 L5.99 15.4 L5.35 13.84 L2.91 13.44 L2.91 10.56 L5.35 10.16 L5.99 8.6 L4.56 6.59 "
                    + "L6.59 4.56 L8.6 5.99 Z M14.75 12 A2.75 2.75 0 1 1 9.25 12 A2.75 2.75 0 1 1 14.75 12 Z",
            fill: ""
        },
        // A disk drive with its light: storage.
        drive: {
            stroke: "M6.9 5 L17.1 5 A1.5 1.5 0 0 1 18.5 6 L21 13 L21 17.5 A1.5 1.5 0 0 1 19.5 19 L4.5 19 "
                    + "A1.5 1.5 0 0 1 3 17.5 L3 13 L5.5 6 A1.5 1.5 0 0 1 6.9 5 Z M3 13 L21 13",
            fill: "M18.6 16 A1.1 1.1 0 1 1 16.4 16 A1.1 1.1 0 1 1 18.6 16 Z"
        },
        folder: {
            stroke: "M5 5.5 L9 5.5 L11.2 7.8 L19 7.8 A1.5 1.5 0 0 1 20.5 9.3 L20.5 17 A1.5 1.5 0 0 1 19 18.5 "
                    + "L5 18.5 A1.5 1.5 0 0 1 3.5 17 L3.5 7 A1.5 1.5 0 0 1 5 5.5 Z",
            fill: ""
        },
        // A box, seen from a corner: a package.
        package: {
            stroke: "M12 3.5 L19.8 7.8 L19.8 16.2 L12 20.5 L4.2 16.2 L4.2 7.8 Z M4.2 7.8 L12 12.1 L19.8 7.8 "
                    + "M12 12.1 L12 20.5",
            fill: ""
        },
        // A bin with its lid.
        trash: {
            stroke: "M4.5 7 L19.5 7 M9.3 7 L9.3 4.2 L14.7 4.2 L14.7 7 M6.3 7 L7.1 18.9 A1.5 1.5 0 0 0 8.6 20.3 "
                    + "L15.4 20.3 A1.5 1.5 0 0 0 16.9 18.9 L17.7 7 M10.2 10.8 L10.4 16.5 M13.8 10.8 L13.6 16.5",
            fill: ""
        }
    })
    readonly property var names: Object.keys(paths)
    readonly property var glyph: has(name) ? paths[name] : null

    function has(wanted) {
        return Object.prototype.hasOwnProperty.call(paths, wanted);
    }

    // glyph may still be the last name's here: ask for this one.
    onNameChanged: {
        if (name !== "" && !has(name))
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
