// A small picture of the connected screens and how they work together: one
// window across them (extend), the same window on each (duplicate), or one of
// them alone (only), with its number, and the others dark.
//
//     ScreensPicture { width: 120; screens: Displays.shapes; arrangement: "only"; one: 1 }
//
// Each screen has its own shape, upright or lying, and stands where it
// stands: to the left or right of the other, or above it. A small screen is
// drawn larger than it is, or there would be no room for its number. Only a
// monitor has a foot.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Item {
    id: picture

    // "extend", "duplicate" or "only".
    property string arrangement: "extend"
    // Which one is on, with "only": its place in screens.
    property int one: 0
    // Each has x, y, width, height and builtIn, as in Displays.shapes. Two
    // equal monitors beside each other while it is not known.
    property var screens: []

    readonly property real stand: Math.max(3, Math.round(width * 0.05))
    readonly property real gap: Math.round(width * 0.06)
    readonly property var known: screens.length > 1 && screens.every(screen => screen.width > 0 && screen.height > 0)
                                 ? screens : [{ x: 0, y: 0, width: 16, height: 10 }, { x: 16, y: 0, width: 16, height: 10 }]
    // One above the other, and not beside it.
    readonly property bool stacked: apart("y", "height") && !apart("x", "width")
    readonly property var places: stacked ? above() : beside()
    // The window across all of them: from the middle of the first to the
    // middle of the last.
    readonly property rect across: windowAcross()

    // None of them shares a part of that direction with another.
    function apart(from: string, size: string): bool {
        return known.every((one, i) => known.every((other, j) =>
            i === j || one[from] + one[size] <= other[from] || other[from] + other[size] <= one[from]));
    }

    // Their shapes, with the largest one's longer side as 1, and in the
    // order of their places.
    function shapes(from: string): var {
        const longest = Math.max(...known.map(screen => Math.max(screen.width, screen.height)));
        return known.map((screen, index) => {
            const longer = Math.max(screen.width, screen.height);
            const part = Math.max(0.6, longer / longest) / longer;
            return { index: index, at: screen[from], width: screen.width * part, height: screen.height * part,
                     foot: stacked || screen.builtIn ? 0 : stand };
        }).sort((one, other) => one.at - other.at);
    }

    function beside(): var {
        const all = shapes("x");
        const room = width - gap * (all.length - 1);
        const wide = all.reduce((sum, shape) => sum + shape.width, 0);
        const size = Math.min(room / wide, ...all.map(shape => (height - shape.foot) / shape.height));
        let x = (room - wide * size) / 2;
        const list = [];
        for (const shape of all) {
            const tall = Math.round(shape.height * size);
            list[shape.index] = { x: Math.round(x), y: Math.round(height - shape.foot - tall),
                                  width: Math.round(shape.width * size), height: tall, foot: shape.foot };
            x += shape.width * size + gap;
        }
        return list;
    }

    function above(): var {
        const all = shapes("y");
        const room = height - gap * (all.length - 1);
        const tall = all.reduce((sum, shape) => sum + shape.height, 0);
        const size = Math.min(room / tall, ...all.map(shape => width / shape.width));
        let y = (room - tall * size) / 2;
        const list = [];
        for (const shape of all) {
            const wide = Math.round(shape.width * size);
            list[shape.index] = { x: Math.round((width - wide) / 2), y: Math.round(y), width: wide,
                                  height: Math.round(shape.height * size), foot: 0 };
            y += shape.height * size + gap;
        }
        return list;
    }

    function windowAcross(): rect {
        const left = Math.min(...places.map(place => place.x + place.width / 2));
        const right = Math.max(...places.map(place => place.x + place.width / 2));
        const top = Math.min(...places.map(place => place.y + place.height / 2));
        const bottom = Math.max(...places.map(place => place.y + place.height / 2));
        if (stacked) {
            const narrowest = Math.min(...places.map(place => place.width));
            return Qt.rect(Math.round(width / 2 - narrowest * 0.3), Math.round(top),
                           Math.round(narrowest * 0.6), Math.round(bottom - top));
        }
        // In the part that all of them have.
        const from = Math.max(...places.map(place => place.y));
        const to = Math.min(...places.map(place => place.y + place.height));
        return Qt.rect(Math.round(left), Math.round(from + (to - from) * 0.2), Math.round(right - left),
                       Math.round((to - from) * 0.6));
    }

    implicitWidth: 120
    implicitHeight: Math.round(width * (stacked ? 0.56 : 0.42))

    Repeater {
        model: picture.known.length

        delegate: Item {
            id: screen

            required property int index
            readonly property var place: picture.places[index] ?? { x: 0, y: 0, width: 0, height: 0, foot: 0 }
            readonly property bool on: picture.arrangement !== "only" || index === picture.one
            readonly property real shorter: Math.min(width, height)

            objectName: "screen-" + index
            x: place.x
            y: place.y
            width: place.width
            height: place.height
            opacity: on ? 1 : 0.45

            Rectangle {
                objectName: "foot"
                anchors.horizontalCenter: parent.horizontalCenter
                y: screen.height
                width: Math.round(screen.width * 0.36)
                height: screen.place.foot
                visible: height > 0
                color: Theme.color.tertiaryLabel
            }
            Rectangle {
                anchors.fill: parent
                radius: Math.max(3, Math.round(screen.shorter * 0.1))
                color: screen.on ? Theme.color.accent : "transparent"
                border.width: 1.5
                border.color: screen.on ? Theme.color.accent : Theme.color.tertiaryLabel
            }
            // What is on it.
            Item {
                anchors.fill: parent
                clip: true
                visible: screen.on

                Label {
                    objectName: "number"
                    anchors.horizontalCenter: parent.horizontalCenter
                    height: screen.height
                    visible: picture.arrangement === "only"
                    color: Theme.color.accentLabel
                    font.pixelSize: Math.max(1, Math.round(screen.shorter * 0.64))
                    emphasized: true
                    text: screen.index + 1
                }
                Rectangle {
                    readonly property rect at: picture.arrangement === "extend"
                        ? Qt.rect(picture.across.x - screen.x, picture.across.y - screen.y, picture.across.width,
                                  picture.across.height)
                        : Qt.rect(Math.round(screen.width * 0.2), Math.round(screen.height * 0.25),
                                  Math.round(screen.width * 0.6), Math.round(screen.height * 0.5))

                    visible: picture.arrangement !== "only"
                    x: at.x
                    y: at.y
                    width: at.width
                    height: at.height
                    radius: 2
                    color: Theme.color.accentLabel
                }
            }
        }
    }
}
