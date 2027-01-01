// The dock's shelf: the apps' icons on a frosted, rounded shelf, the pinned
// apps first and, past a thin divider, the other apps with windows, with a
// dot under each app that runs. Under the pointer the icons grow, the
// nearest most and its neighbours less, and the name of the one under the
// pointer shows above it. An app that is starting bounces until its window
// shows; under Reduce Motion its dot pulses instead, and the icons grow
// without easing in. A tap starts an app or brings its window forward; a
// right click, or an app held, asks for its menu (DockMenu).
//
// The dock is two of these, one over the other. The one on the desktop
// (Dock.qml) sits under the apps' windows and always shows, where they leave
// it room. The one in front (front, DockFront.qml) sits over the windows
// and shows only when brought forward: by the pointer or a finger at the
// screen's bottom edge under it, or, while windows show, by the pointer on
// the dock under them. It goes back a moment after the pointer leaves it,
// or a while after the last touch. Over windows (mode Behind) it fades in
// where the dock is; over a maximised window (mode Hide), which covers the
// dock, it slides up from below the edge and back down. Under Reduce Motion
// it only fades. With no window showing (mode Rest) it stays back.
//
//     DockShelf { model: DockApps; onActivated: index => DockApps.activate(index) }
//
// It is an Item, so tests can drive it. Dock.qml and DockFront.qml put it in
// a layer-shell window as wide as the screen and as tall as the shelf, the
// room above it and the gap under it, so the icons can grow and the shelf
// slide without the surface changing size; inputRect is all of it that
// takes the pointer.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

Item {
    id: shelf

    // What shows of the apps' windows (Windows.showing): none, windows, or a
    // maximised one.
    enum Mode {
        Rest,
        Behind,
        Hide
    }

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
    // The shelf in front, over the apps' windows, and what shows of them.
    property bool front: false
    property int mode: DockShelf.Rest
    // The pointer is on the dock under the windows: the shelf in front
    // comes forward over it and stays while it is there.
    property bool held: false
    // How tall the strip along the edge is that brings the shelf forward.
    property int revealHeight: 2
    // An app from the home screen is over it, to be added.
    property bool dropTarget: false
    // How long the shelf stays after the pointer leaves it, and after the
    // last touch, in milliseconds.
    property int hideDelay: 600
    property int touchHold: 3000
    // Whether the shelf shows or is on its way.
    readonly property bool shown: !front || revealed
    // Whether it is all the way out of sight.
    readonly property bool hidden: !body.visible
    // Brought forward by the pointer or a touch.
    property bool revealed: false
    // Whether the pointer is on it.
    readonly property bool pointerOn: hover.hovered

    readonly property int padding: Math.max(6, Math.round(iconSize * 0.16))
    readonly property int spacing: Math.max(3, Math.round(iconSize * 0.1))
    readonly property int dividerWidth: 1
    readonly property int shelfHeight: iconSize + 2 * padding
    readonly property int grownSize: Math.round(iconSize * magnification)
    readonly property int nameHeight: Theme.type.footnote.lineHeight + 2 * Theme.space.xs
    // Above the shelf: room for the grown icons and a name over them.
    readonly property int headroom: grownSize - iconSize + Theme.space.xs + nameHeight
    // How far below its place the shelf in front goes when it hides over a
    // maximised window: out of the window, with its shadow.
    readonly property int hiddenOffset: shelfHeight + bottomGap + 4
    // The shelf where it is drawn.
    readonly property rect shelfRect: Qt.rect(pill.x, body.y + pill.y, pill.width, pill.height)
    // What takes the pointer. Shown: the shelf, and while the pointer is on
    // it the grown icons above it too; in front also the gap under it, so
    // the pointer coming up from the edge stays on it. Not shown: the strip
    // along the edge under it.
    readonly property rect inputRect: {
        if (!shown)
            return Qt.rect(pill.x, height - revealHeight, pill.width, revealHeight);
        const top = grow > 0 || hover.hovered ? headroom - (grownSize - iconSize) : headroom;
        const bottom = front ? height : headroom + shelfHeight;
        return Qt.rect(pill.x, top, pill.width, bottom - top);
    }
    readonly property alias count: icons.count
    // Whether every icon has its picture.
    readonly property bool loaded: {
        for (let i = 0; i < icons.count; i++) {
            const slot = icons.itemAt(i) as DockSlot;
            if (slot && !slot.loaded)
                return false;
        }
        return true;
    }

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
    // An app's menu, over its icon; anchor is that in the shelf's
    // coordinates.
    signal menuRequested(string key, rect anchor, bool touch)
    // A finger on it: the dock under the windows tells the one in front.
    signal touched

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

    // Sends the shelf in front back after a while, unless the pointer is
    // on it by then.
    function hideAfter(delay: int) {
        hideTimer.interval = delay;
        hideTimer.restart();
    }

    // Brings the shelf in front forward, for a while at least: with no
    // window showing there is nothing to come over.
    function reveal(hold: int) {
        if (!front || mode === DockShelf.Rest)
            return;
        revealed = true;
        hideAfter(hold);
    }

    implicitHeight: headroom + shelfHeight + bottomGap

    // Windows have come, gone or changed: the shelf in front stays while
    // the pointer is on it, and goes back once it leaves.
    onModeChanged: {
        hideTimer.stop();
        revealed = front && mode !== DockShelf.Rest && (hover.hovered || held);
    }
    onHeldChanged: {
        if (held)
            reveal(hideDelay);
        else if (revealed && !hover.hovered)
            hideAfter(hideDelay);
    }

    Timer {
        id: hideTimer

        onTriggered: {
            if (!hover.hovered && !shelf.held)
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
                if (!shelf.front || shelf.mode === DockShelf.Rest)
                    return;
                if (hovered) {
                    hideTimer.stop();
                    shelf.revealed = true;
                } else if (shelf.revealed) {
                    shelf.hideAfter(shelf.hideDelay);
                }
            }
        }

        // A finger: no hover to leave, so the shelf in front stays a while
        // after each touch. It only watches, and taps still reach the icons.
        PointHandler {
            acceptedDevices: PointerDevice.TouchScreen
            onActiveChanged: {
                if (active) {
                    shelf.touched();
                    shelf.reveal(shelf.touchHold);
                }
            }
        }
    }

    // The shelf, its icons and the name. In front they fade in and out
    // together, and over a maximised window also slide up from below the
    // window and back down, but not under Reduce Motion.
    Item {
        id: body

        width: shelf.width
        height: shelf.height
        y: shelf.front && shelf.mode === DockShelf.Hide && !shelf.shown && !Theme.reduceMotion ? shelf.hiddenOffset : 0
        opacity: shelf.shown ? 1 : 0
        visible: shelf.shown || opacity > 0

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

        // In front, over the apps, the shelf casts a little shadow, to stand
        // off them.
        Rectangle {
            x: pill.x
            y: pill.y + 2
            width: pill.width
            height: pill.height
            radius: pill.radius
            color: Theme.color.shadow
            visible: shelf.front
        }

        MaterialRect {
            id: pill

            x: row.x - shelf.padding
            y: shelf.headroom
            width: row.width + 2 * shelf.padding
            height: shelf.shelfHeight
            radius: Math.round(height * 0.3)
            // On the desktop the thin material; in front, over apps whose
            // colours the wallpaper's blur does not match, the thick one,
            // mostly the theme's own colour.
            material: shelf.front ? Theme.material.thick : Theme.material.thin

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

            Rectangle {
                objectName: "dropTarget"
                anchors.fill: parent
                radius: pill.radius
                color: Theme.color.fill
                border.width: 2
                border.color: Theme.color.accent
                opacity: shelf.dropTarget ? 1 : 0
                visible: opacity > 0

                Behavior on opacity {
                    NumberAnimation {
                        duration: Theme.motion.fade
                    }
                }
            }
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
                    onMenuRequested: touch => {
                        const left = mapToItem(shelf, iconLeft, 0).x;
                        shelf.menuRequested(key, Qt.rect(left, shelf.shelfRect.y, width - iconLeft, shelf.shelfHeight), touch);
                    }
                    onActivated: {
                        shelf.activated(index);
                        // Tapped with a finger: the app comes forward, and the
                        // shelf in front goes back.
                        if (shelf.revealed && !hover.hovered)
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
