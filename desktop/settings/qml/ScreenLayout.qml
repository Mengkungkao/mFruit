// Where the screens stand, drawn to size: each can be dragged to another side
// of the other, or moved there with the arrow keys. It comes to rest where
// the desktop has it (DisplaySettings.layout).
//
//     ScreenLayout { display: page.display }
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Item {
    id: root
    objectName: "screenLayout"

    required property DisplaySettings display
    readonly property var screens: display.layout
    // Around all of them, in the desktop's pixels.
    readonly property rect all: {
        let right = 1;
        let bottom = 1;
        for (const screen of screens) {
            right = Math.max(right, screen.x + screen.width);
            bottom = Math.max(bottom, screen.y + screen.height);
        }
        return Qt.rect(0, 0, right, bottom);
    }
    readonly property real fitting: Math.min((width - 2 * Theme.space.xxl) / all.width,
                                             (height - 2 * Theme.space.xl) / all.height)
    readonly property real originX: (width - all.width * fitting) / 2
    readonly property real originY: (height - all.height * fitting) / 2

    implicitWidth: 320
    implicitHeight: 200

    Repeater {
        // By their number, so that a screen that moves is the same item.
        model: root.screens.length

        delegate: Item {
            id: screen

            required property int index
            readonly property var info: root.screens[index]
                                        ?? { name: "", title: "", x: 0, y: 0, width: 0, height: 0, main: false }
            readonly property real restX: root.originX + info.x * root.fitting
            readonly property real restY: root.originY + info.y * root.fitting
            // How far it has been dragged.
            property point moved: Qt.point(0, 0)

            objectName: "place-" + info.name
            x: restX + moved.x
            y: restY + moved.y
            z: area.pressed ? 1 : 0
            width: info.width * root.fitting
            height: info.height * root.fitting
            activeFocusOnTab: true

            Accessible.role: Accessible.Button
            Accessible.name: info.title + (info.main ? ", main screen" : "")
            Accessible.description: "The arrow keys move it to another side."

            Behavior on x {
                enabled: !area.pressed && !Theme.reduceMotion

                Spring {
                    preset: Theme.motion.smooth
                }
            }
            Behavior on y {
                enabled: !area.pressed && !Theme.reduceMotion

                Spring {
                    preset: Theme.motion.smooth
                }
            }

            Keys.onPressed: event => {
                const sides = { [Qt.Key_Left]: "left", [Qt.Key_Right]: "right", [Qt.Key_Up]: "above",
                                [Qt.Key_Down]: "below" };
                // Alt+Left goes back, as everywhere.
                if (sides[event.key] === undefined || (event.modifiers & Qt.AltModifier))
                    return;
                event.accepted = true;
                root.display.placeBeside(info.name, sides[event.key]);
            }

            Rectangle {
                anchors.fill: parent
                anchors.margins: 1
                radius: Theme.radius.xs
                color: Qt.tint(Theme.color.secondaryGroupedBackground,
                               Qt.alpha(Theme.color.accent, area.pressed ? 0.45 : 0.25))
                border.width: 1.5
                border.color: Theme.color.accent

                // The status bar, which marks the main one.
                Rectangle {
                    objectName: "mainMark"

                    x: 3
                    y: 3
                    width: parent.width - 6
                    height: Math.max(4, Math.round(parent.height * 0.08))
                    radius: 2
                    color: Theme.color.accent
                    visible: screen.info.main
                }
                Label {
                    anchors.centerIn: parent
                    width: parent.width - Theme.space.xs
                    horizontalAlignment: Text.AlignHCenter
                    textStyle: Theme.type.footnote
                    elide: Text.ElideRight
                    text: screen.info.title
                }
            }
            Rectangle {
                anchors.fill: parent
                anchors.margins: -3
                radius: Theme.radius.xs + 3
                color: "transparent"
                border.width: 2
                border.color: Theme.color.focusRing
                visible: screen.activeFocus
            }

            MouseArea {
                id: area

                property point from

                anchors.fill: parent
                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                // The page does not scroll away with it.
                preventStealing: true
                onPressed: mouse => {
                    from = mapToItem(root, mouse.x, mouse.y);
                    screen.forceActiveFocus(Qt.MouseFocusReason);
                }
                onPositionChanged: mouse => {
                    const at = mapToItem(root, mouse.x, mouse.y);
                    screen.moved = Qt.point(at.x - from.x, at.y - from.y);
                }
                onReleased: {
                    const at = Qt.point((screen.restX + screen.moved.x - root.originX) / root.fitting,
                                        (screen.restY + screen.moved.y - root.originY) / root.fitting);
                    const far = Math.hypot(screen.moved.x, screen.moved.y) >= Application.styleHints.startDragDistance;
                    // It glides from where it was let go of.
                    screen.moved = Qt.point(0, 0);
                    if (far)
                        root.display.place(screen.info.name, Math.round(at.x), Math.round(at.y));
                }
                onCanceled: screen.moved = Qt.point(0, 0)
            }
        }
    }
}
