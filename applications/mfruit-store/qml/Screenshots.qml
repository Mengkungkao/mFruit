// An app's screenshots beside each other, from one edge of the page to the
// other, all of one height. It keeps room for them while the server is asked,
// and is not there when there are none.
//
// A finger moves them, the arrows go from one to the next, and a mouse has a
// button at each side; its wheel is the page's. Those that are seen are got
// from the server first, and then the next ones, before they are.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import MFruit

Item {
    id: strip

    required property AppPictures pictures
    // From the edges of the page to its words, where the first one begins.
    property real margin: 0
    property real mostHeight: 320
    // The one that the keyboard is on.
    property int current: 0
    // Those that could not be got, or are no pictures, by their numbers.
    property var gone: []
    // The last one that is asked for, and how many are there or could not be
    // got: with several asked for, any of them can be first.
    property int wantedTo: -1
    property int settled: 0
    readonly property alias position: flick.contentX
    readonly property real room: width - 2 * margin
    // Until they are known, what most of them look like.
    readonly property var shapes: pictures.looking ? [{ width: 16, height: 9 }, { width: 16, height: 9 }]
                                                   : pictures.list
    // As high as the widest one can be, whole.
    readonly property real pictureHeight: {
        const widest = shapes.reduce((most, one) => Math.max(most, one.width / one.height), 1);
        return Math.round(Math.min(mostHeight, Math.max(140, room / widest)));
    }
    // Where each of them is.
    readonly property real spacing: Theme.space.sm
    readonly property var widths: shapes.map(one => Math.round(Math.min(room, pictureHeight * one.width / one.height)))
    readonly property var places: {
        let next = 0;
        return widths.map((width, index) => {
            const place = next;
            if (!gone.includes(index))
                next += width + spacing;
            return place;
        });
    }
    readonly property real end: Math.max(0, flick.contentWidth - flick.width)

    visible: pictures.looking || pictures.list.length > gone.length
    implicitHeight: pictureHeight + 2 * Theme.space.xxs
    activeFocusOnTab: !pictures.looking

    Accessible.role: Accessible.List
    Accessible.name: "Screenshots"

    // Asks for those that are seen, and for one more when all of them came.
    function load() {
        if (pictures.looking)
            return;
        const right = flick.contentX + flick.width;
        for (let i = wantedTo + 1; i < places.length; i++) {
            if (places[i] + margin < right || (i === settled && places[i] < right + flick.width))
                wantedTo = i;
        }
    }

    onPlacesChanged: Qt.callLater(load)
    onSettledChanged: Qt.callLater(load)
    onPositionChanged: Qt.callLater(load)
    onWidthChanged: Qt.callLater(load)

    // The next one that is there, in this direction.
    function step(by) {
        for (let next = current + by; next >= 0 && next < repeater.count; next += by) {
            if (repeater.itemAt(next).visible) {
                current = next;
                break;
            }
        }
        const picture = repeater.itemAt(current);
        if (picture.x < flick.contentX)
            move(picture.x);
        else if (picture.x + picture.width > flick.contentX + room)
            move(picture.x + picture.width - room);
    }

    // As many as there is room for, the first of them where the words begin.
    function turn(by) {
        let to = by > 0 ? end : 0;
        for (let i = 0; i < repeater.count; i++) {
            const picture = repeater.itemAt(i);
            if (!picture.visible)
                continue;
            if (by > 0 ? picture.x > flick.contentX + 1 && picture.x + picture.width > flick.contentX + room + 1
                       : picture.x >= flick.contentX - room && picture.x < flick.contentX - 1) {
                to = picture.x;
                break;
            }
        }
        move(to);
    }

    function move(to) {
        moving.stop();
        moving.to = Math.max(0, Math.min(end, to));
        moving.start();
    }

    Connections {
        target: strip.pictures

        function onChanged() {
            strip.current = 0;
            strip.gone = [];
            strip.settled = 0;
            strip.wantedTo = -1;
            moving.stop();
            flick.contentX = 0;
        }
    }

    Keys.onLeftPressed: step(-1)
    Keys.onRightPressed: step(1)

    HoverHandler {
        id: hover
    }

    NumberAnimation {
        id: moving

        target: flick
        property: "contentX"
        duration: Theme.motion.medium
        easing.type: Theme.motion.easeOut
    }

    Flickable {
        id: flick

        anchors.fill: parent
        contentWidth: strip.widths.reduce((sum, width, index) => {
            return strip.gone.includes(index) ? sum : sum + width + strip.spacing;
        }, 2 * strip.margin - strip.spacing)
        contentHeight: height
        flickableDirection: Flickable.HorizontalFlick
        boundsBehavior: Flickable.StopAtBounds
        interactive: strip.end > 0
        clip: true
        onMovementStarted: moving.stop()
        // The window became wider.
        onWidthChanged: contentX = Math.min(contentX, strip.end)

        Item {
            x: strip.margin
            y: Theme.space.xxs

            Repeater {
                id: repeater

                model: strip.shapes

                Item {
                    id: picture

                    required property var modelData
                    required property int index
                    readonly property bool ready: image.status === Image.Ready
                    readonly property string url: modelData.url ?? ""

                    objectName: "picture-" + index
                    x: strip.places[index] ?? 0
                    width: strip.widths[index] ?? 0
                    height: strip.pictureHeight
                    visible: !strip.gone.includes(index)

                    Accessible.role: Accessible.Graphic
                    Accessible.name: "Screenshot " + (index + 1) + (modelData.caption ? ": " + modelData.caption : "")
                    Accessible.ignored: strip.pictures.looking

                    Image {
                        id: image

                        anchors.fill: parent
                        // The software renderer fills no outline with it.
                        visible: GraphicsInfo.api === GraphicsInfo.Software
                        source: picture.index <= strip.wantedTo ? picture.url : ""
                        sourceSize.height: Math.ceil(strip.mostHeight * Screen.devicePixelRatio)
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        onStatusChanged: {
                            if (status !== Image.Error && status !== Image.Ready)
                                return;
                            strip.settled++;
                            if (status === Image.Ready)
                                return;
                            strip.gone = strip.gone.concat(picture.index);
                            if (strip.current === picture.index)
                                strip.step(1);
                        }
                    }
                    Squircle {
                        anchors.fill: parent
                        visible: !(picture.ready && image.visible)
                        radius: Theme.radius.card
                        color: Theme.color.tertiaryFill
                        fillItem: picture.ready ? image : null
                    }
                    // Its edge, on a background of its own colour.
                    Squircle {
                        anchors.fill: parent
                        anchors.margins: 0.5
                        radius: Theme.radius.card
                        borderColor: Theme.dark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(0, 0, 0, 0.12)
                        borderWidth: 1
                    }
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: -3
                        radius: Theme.radius.card + 3
                        visible: strip.activeFocus && strip.current === picture.index
                        color: "transparent"
                        border.width: 2
                        border.color: Theme.color.focusRing
                    }
                }
            }
        }
    }

    component TurnButton: T.AbstractButton {
        id: button

        property string glyph: ""

        anchors.verticalCenter: parent.verticalCenter
        width: Theme.space.touchTarget
        height: Theme.space.touchTarget
        focusPolicy: Qt.NoFocus

        Accessible.role: Accessible.Button
        Accessible.name: text

        background: Rectangle {
            radius: Theme.radius.pill
            color: Theme.color.secondaryGroupedBackground
            border.width: 1
            border.color: Theme.color.separator

            Rectangle {
                anchors.fill: parent
                radius: parent.radius
                visible: button.down
                color: Theme.color.highlight
            }
        }
        contentItem: Item {
            Glyph {
                anchors.centerIn: parent
                name: button.glyph
                size: 20
                color: Theme.color.label
            }
        }
    }

    TurnButton {
        objectName: "earlierPictures"

        x: Math.max(Theme.space.xs, strip.margin - width - Theme.space.xs)
        visible: hover.hovered && flick.contentX > 1
        glyph: "chevronLeft"
        text: "Earlier Screenshots"
        onClicked: strip.turn(-1)
    }
    TurnButton {
        objectName: "laterPictures"

        x: parent.width - width - Math.max(Theme.space.xs, strip.margin - width - Theme.space.xs)
        visible: hover.hovered && flick.contentX < strip.end - 1
        glyph: "chevronRight"
        text: "More Screenshots"
        onClicked: strip.turn(1)
    }
}
