// The dock's shelf: the apps' icons on a frosted, rounded shelf, the pinned
// apps first and, past a thin divider, the other apps with windows, with a
// dot under each app that runs. Under the pointer the icons grow, the
// nearest most and its neighbours less, and the name of the one under the
// pointer shows above it. An app that is starting bounces until its window
// shows; under Reduce Motion its dot pulses instead, and the icons grow
// without easing in. A tap starts an app or brings its window forward.
//
// With autoHide on, the shelf slides down out of sight. The pointer at the
// screen's bottom edge under it, or a finger there, brings it back up over
// whatever is on the screen; it slides away again a moment after the
// pointer leaves it, or a while after the last touch. Under Reduce Motion it
// fades instead of sliding.
//
//     DockShelf { model: DockApps; onActivated: index => DockApps.activate(index) }
//
// It is an Item, so tests can drive it. Dock.qml puts it in a layer-shell
// window as wide as the screen and as tall as the shelf, the room above it
// and the gap under it, so the icons can grow and the shelf slide without
// the surface changing size; inputRect is all of it that takes the pointer.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

Item {
    id: shelf

    // The apps: DockApps, or a model with its roles (name, iconName,
    // running, active, launching, firstUnpinned).
    required property var model
    // The icons' side at rest, in pixels.
    property int iconSize: 44
    // How big the icon under the pointer grows.
    property real magnification: 1.5
    // The wallpaper blurred once (ShellBackdrop's texture) for the material,
    // and where this item's top left is on the screen.
    property Item backdrop: null
    property point screenPosition: Qt.point(0, 0)
    // The room under the shelf, down to the screen's edge.
    property int bottomGap: 0
    // Hide the shelf until the pointer or a finger comes to the edge.
    // Dock.qml turns it on while an app's window shows.
    property bool autoHide: false
    // How tall the strip along the edge is that brings the shelf back.
    property int revealHeight: 2
    // How long the shelf stays after the pointer leaves it, and after the
    // last touch, in milliseconds.
    property int hideDelay: 600
    property int touchHold: 3000
    // Whether the shelf shows or is on its way up.
    readonly property bool shown: !autoHide || revealed
    // Whether it is all the way out of sight.
    readonly property bool hidden: !body.visible
    // Brought back by the pointer or a touch, while autoHide is on.
    property bool revealed: false

    readonly property int padding: Math.max(6, Math.round(iconSize * 0.16))
    readonly property int spacing: Math.max(3, Math.round(iconSize * 0.1))
    readonly property int dividerWidth: 1
    readonly property int shelfHeight: iconSize + 2 * padding
    readonly property int grownSize: Math.round(iconSize * magnification)
    readonly property int nameHeight: Theme.type.footnote.lineHeight + 2 * Theme.space.xs
    // Above the shelf: room for the grown icons and a name over them.
    readonly property int headroom: grownSize - iconSize + Theme.space.xs + nameHeight
    // How far below its place the shelf goes when it hides: out of the
    // window, with its shadow.
    readonly property int hiddenOffset: shelfHeight + bottomGap + 4
    // The shelf where it is drawn.
    readonly property rect shelfRect: Qt.rect(pill.x, body.y + pill.y, pill.width, pill.height)
    // What takes the pointer. Shown: the shelf, and while the pointer is on
    // it the grown icons above it too; with autoHide also the gap under it,
    // so the pointer coming up from the edge stays on it. Hidden: the strip
    // along the edge under it.
    readonly property rect inputRect: {
        if (!shown)
            return Qt.rect(pill.x, height - revealHeight, pill.width, revealHeight);
        const top = grow > 0 || hover.hovered ? headroom - (grownSize - iconSize) : headroom;
        const bottom = autoHide ? height : headroom + shelfHeight;
        return Qt.rect(pill.x, top, pill.width, bottom - top);
    }
    readonly property alias count: icons.count

    // How far the icons have grown: 0 at rest, 1 with the pointer on the
    // dock. The pointer is kept from the middle of the shelf, and stays
    // where it was when it leaves, so the icons shrink back in place.
    property real grow: hover.hovered ? 1 : 0
    property real pointer: 0
    // The app under the pointer, whose name shows: -1 for none.
    readonly property int hoveredIndex: {
        if (!hover.hovered)
            return -1;
        const x = pointer + width / 2 - row.x;
        for (let i = 0; i < icons.count; i++) {
            const slot = icons.itemAt(i) as DockSlot;
            if (slot && x >= slot.x + slot.iconLeft - spacing / 2 && x < slot.x + slot.width + spacing / 2)
                return i;
        }
        return -1;
    }
    // The first app that is not pinned, when there are pinned ones before
    // it: the divider goes before it.
    readonly property int dividerIndex: {
        for (let i = 1; i < icons.count; i++) {
            const slot = icons.itemAt(i) as DockSlot;
            if (slot && slot.firstUnpinned)
                return i;
        }
        return -1;
    }
    readonly property real restWidth: icons.count * iconSize + Math.max(0, icons.count - 1) * spacing
                                      + (dividerIndex > 0 ? dividerWidth + spacing : 0)

    signal activated(int index)

    // Where an icon's middle is with nothing grown, from the middle of the
    // shelf. The pointer is measured against these, not against the icons
    // as they grow, so they do not slide away under it.
    function restCentre(index: int): real {
        const divider = dividerIndex > 0 && index >= dividerIndex ? dividerWidth + spacing : 0;
        return index * (iconSize + spacing) + iconSize / 2 + divider - restWidth / 2;
    }

    // How much an icon grows: most under the pointer, less with distance,
    // not at all two and a half icons away.
    function scaleAt(index: int): real {
        if (!(grow > 0))
            return 1;
        const reach = 2.5 * (iconSize + spacing);
        const distance = Math.abs(pointer - restCentre(index));
        if (distance >= reach)
            return 1;
        return 1 + (magnification - 1) * grow * (1 + Math.cos(Math.PI * distance / reach)) / 2;
    }

    // Hides the shelf after a while, unless the pointer is on it by then.
    function hideAfter(delay: int) {
        hideTimer.interval = delay;
        hideTimer.restart();
    }

    implicitHeight: headroom + shelfHeight + bottomGap

    // An app's window has come or gone: the shelf stays while the pointer
    // is on it, and hides once it leaves.
    onAutoHideChanged: {
        hideTimer.stop();
        revealed = autoHide && hover.hovered;
    }

    Timer {
        id: hideTimer

        onTriggered: {
            if (!hover.hovered)
                shelf.revealed = false;
        }
    }

    Behavior on grow {
        NumberAnimation {
            duration: Theme.motion.fast
            easing.type: Theme.motion.easeOut
        }
    }

    // Where the pointer counts: the input region, so a test without one
    // behaves as the dock does with it.
    Item {
        x: shelf.inputRect.x
        y: shelf.inputRect.y
        width: shelf.inputRect.width
        height: shelf.inputRect.height

        HoverHandler {
            id: hover

            onPointChanged: {
                if (hovered)
                    shelf.pointer = point.position.x + parent.x - shelf.width / 2;
            }
            onHoveredChanged: {
                if (!shelf.autoHide)
                    return;
                if (hovered) {
                    hideTimer.stop();
                    shelf.revealed = true;
                } else if (shelf.revealed) {
                    shelf.hideAfter(shelf.hideDelay);
                }
            }
        }

        // A finger: no hover to leave, so the shelf stays a while after
        // each touch. It only watches, and taps still reach the icons.
        PointHandler {
            acceptedDevices: PointerDevice.TouchScreen
            onActiveChanged: {
                if (active && shelf.autoHide) {
                    shelf.revealed = true;
                    shelf.hideAfter(shelf.touchHold);
                }
            }
        }
    }

    // The shelf, its icons and the name: they slide down out of the window
    // together when it hides, or under Reduce Motion fade.
    Item {
        id: body

        width: shelf.width
        height: shelf.height
        y: shelf.shown || Theme.reduceMotion ? 0 : shelf.hiddenOffset
        opacity: shelf.shown || !Theme.reduceMotion ? 1 : 0
        visible: shelf.shown || (opacity > 0 && y < shelf.hiddenOffset)

        Behavior on y {
            NumberAnimation {
                duration: Theme.motion.medium
                easing.type: Theme.motion.easeOut
            }
        }
        Behavior on opacity {
            NumberAnimation {
                duration: Theme.motion.fade
            }
        }

        // Over an app the shelf casts a little shadow, to stand off it.
        Rectangle {
            x: pill.x
            y: pill.y + 2
            width: pill.width
            height: pill.height
            radius: pill.radius
            color: Theme.color.shadow
            opacity: shelf.autoHide ? 1 : 0

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.motion.fade
                }
            }
        }

        MaterialRect {
            id: pill

            x: row.x - shelf.padding
            y: shelf.headroom
            width: row.width + 2 * shelf.padding
            height: shelf.shelfHeight
            radius: Math.round(height * 0.3)
            // Over the wallpaper the thin material; over an app, whose
            // colours the wallpaper's blur does not match, the thick one,
            // mostly the theme's own colour.
            material: shelf.autoHide ? Theme.material.thick : Theme.material.thin

            // At rest, an app coming or going: the shelf glides to its new
            // width with the icons. Under the pointer it follows them at once.
            Behavior on width {
                enabled: shelf.grow === 0

                NumberAnimation {
                    duration: Theme.motion.fast
                    easing.type: Theme.motion.easeOut
                }
            }
            backdrop: shelf.backdrop
            backdropOffset: Qt.point(shelf.screenPosition.x + x, shelf.screenPosition.y + body.y + y)
        }

        Row {
            id: row

            // At least one icon wide: an empty dock (none of its apps is
            // installed, none has a window) is still a dock.
            x: Math.round((shelf.width - width) / 2)
            y: shelf.headroom + shelf.padding
            width: Math.max(implicitWidth, shelf.iconSize)
            spacing: shelf.spacing
            // At rest, the icons slide to their new places when an app comes or
            // goes, and the row to its new middle. Not under the pointer, where
            // they move with it.
            move: shelf.grow === 0 ? slide : null

            Behavior on x {
                enabled: shelf.grow === 0

                NumberAnimation {
                    duration: Theme.motion.fast
                    easing.type: Theme.motion.easeOut
                }
            }

            Transition {
                id: slide

                NumberAnimation {
                    property: "x"
                    duration: Theme.motion.fast
                    easing.type: Theme.motion.easeOut
                }
            }

            add: Transition {
                NumberAnimation {
                    property: "opacity"
                    from: 0
                    to: 1
                    duration: Theme.motion.fade
                }
            }

            Repeater {
                id: icons

                model: shelf.model

                delegate: DockSlot {
                    iconSize: shelf.iconSize
                    magnification: shelf.magnification
                    spacing: shelf.spacing
                    padding: shelf.padding
                    dividerWidth: shelf.dividerWidth
                    grown: shelf.scaleAt(index)
                    onActivated: {
                        shelf.activated(index);
                        // Tapped with a finger: the app comes forward, and the
                        // shelf goes.
                        if (shelf.autoHide && !hover.hovered)
                            shelf.hideAfter(shelf.hideDelay);
                    }
                }
            }
        }

        // The name of the app under the pointer, over its icon. It fades out
        // where it was.
        MaterialRect {
            id: name

            readonly property DockSlot hovered: shelf.hoveredIndex >= 0 ? icons.itemAt(shelf.hoveredIndex) as DockSlot : null
            property DockSlot slot: null

            objectName: "dockName"
            width: nameLabel.implicitWidth + 2 * Theme.space.sm
            height: shelf.nameHeight
            // Over the icon, but on the screen: a long name near an end of the
            // dock moves in.
            x: slot ? Math.max(0, Math.min(shelf.width - width,
                                           Math.round(row.x + slot.x + slot.iconLeft + slot.iconSize * slot.grown / 2 - width / 2)))
                    : 0
            y: slot ? Math.round(row.y + shelf.iconSize - shelf.iconSize * slot.grown - Theme.space.xs - height) : 0
            radius: Theme.radius.control
            material: Theme.material.regular
            backdrop: shelf.backdrop
            backdropOffset: Qt.point(shelf.screenPosition.x + x, shelf.screenPosition.y + body.y + y)
            opacity: hovered ? 1 : 0
            visible: opacity > 0

            onHoveredChanged: {
                if (hovered)
                    slot = hovered;
            }

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.motion.fade
                }
            }

            Label {
                id: nameLabel

                anchors.centerIn: parent
                textStyle: Theme.type.footnote
                text: name.slot ? name.slot.name : ""
            }
        }
    }
}
