// The dock's shelf: the apps' icons on a frosted, rounded shelf, the pinned
// apps first and, past a thin divider, the other apps with windows, with a
// dot under each app that runs. Under the pointer the icons grow, the
// nearest most and its neighbours less, and the name of the one under the
// pointer shows above it. An app that is starting bounces until its window
// shows; under Reduce Motion its dot pulses instead, and the icons grow
// without easing in. A tap starts an app or brings its window forward; a
// right click, or an app held, asks for its menu (DockMenu).
//
// While the home screen is arranged (arranging), an app that is pressed and
// moved is dragged: along the shelf the others make room, and it lands where it is let go (placed). One that is not
// pinned stays past the divider, or is pinned when dropped before it. Off
// the shelf, a pinned app leaves it (takenOut). The icon under the pointer
// is drawn by DockDrag, over the whole screen. An app dragged here from the
// home screen (dropTarget) gets room in the same way.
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
    // In front for as long as windows show (Always Visible).
    property bool always: false
    // The one on the desktop is away (Hidden), but for an app that is dragged
    // to it: the one in front comes up when it is wanted.
    property bool away: false
    // How tall the strip along the edge is that brings the shelf forward.
    property int revealHeight: 2
    // The home screen is being arranged: only then are apps dragged.
    property bool arranging: false
    // An app from the home screen is over it, to be added: which, and how
    // far from the middle of the shelf.
    property bool dropTarget: false
    property string dropKey: ""
    property real dropX: 0
    // How long the shelf stays after the pointer leaves it, and after the
    // last touch, in milliseconds.
    property int hideDelay: 600
    property int touchHold: 3000
    // Whether the shelf shows or is on its way.
    readonly property bool shown: front ? revealed || (always && mode !== DockShelf.Rest) : !away || dropTarget
    // Whether it has come all the way, and the one on the desktop is not drawn
    // meanwhile (replaced): only one dock is seen at a time.
    readonly property bool inPlace: shown && body.opacity === 1 && body.y === 0
    property bool replaced: false
    // Over apps, whose colours the wallpaper's blur does not match: the thick
    // material, mostly the theme's own colour, and a little shadow. The one on
    // the desktop too while windows show, so that the two look the same.
    property bool solid: front
    // Whether it is all the way out of sight.
    readonly property bool hidden: !body.visible
    // Brought forward by the pointer or a touch.
    property bool revealed: false
    // Whether the pointer is on it.
    readonly property bool pointerOn: hover.hovered

    // The app dragged from here, or "", where the pointer is and whether that
    // is still on the shelf.
    property string dragKey: ""
    property string dragName: ""
    property string dragIcon: ""
    property point dragPoint: Qt.point(0, 0)
    property bool overShelf: true
    // DockDrag draws it, so its place here is empty; and the app that is on
    // its way to its place, which stays empty until DockDrag says so.
    property bool carried: false
    property string landingKey: ""
    readonly property bool moving: dragKey !== "" || dropTarget
    readonly property int movingIndex: moving ? indexOf(dragKey !== "" ? dragKey : dropKey) : -1
    // The pinned apps come first.
    readonly property int pinnedCount: {
        for (let i = 0; i < icons.count; i++) {
            const slot = icons.itemAt(i) as DockSlot;
            if (slot && slot.firstUnpinned)
                return i;
        }
        return icons.count;
    }
    readonly property bool dragPinned: dragKey !== "" && movingIndex >= 0 && movingIndex < pinnedCount
    readonly property real step: iconSize + spacing
    // Where the moved app would be among the others, in icons from the
    // first one's left edge.
    readonly property real movedTo: {
        const others = count - (movingIndex >= 0 ? 1 : 0);
        const x = dragKey !== "" ? dragPoint.x - width / 2 : dropX;
        return (x + ((others + 1) * step - spacing + (dividerIndex > 0 ? dividerWidth + spacing : 0)) / 2) / step;
    }
    // An app that is not pinned keeps its place, unless it is well before the
    // divider. One without a desktop file cannot be pinned.
    readonly property bool stays: dragKey !== "" && movingIndex >= pinnedCount
                                  && (!overShelf || movedTo >= pinnedCount + 0.25 || dragKey.startsWith("appid:"))
    // The room for it: its place among the others, or -1 for none.
    readonly property int gapAt: !moving ? -1 : stays ? movingIndex : dragKey !== "" && !overShelf ? -1
                                 : Math.max(0, Math.min(Math.floor(movedTo), pinnedCount - (movingIndex >= 0 && movingIndex < pinnedCount ? 1 : 0)))
    // How many icons wider the shelf is with that.
    readonly property int extra: moving ? (gapAt >= 0 ? 1 : 0) - (movingIndex >= 0 ? 1 : 0) : 0
    // An empty shelf is still one icon wide.
    property real spread: extra < 0 ? Math.max(-step, Math.min(0, iconSize - restWidth)) : extra * step
    // The apps have changed places: everything is where it was drawn, and
    // nothing slides.
    property bool settling: false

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
    // Where an app from the home screen is over it: the shelf at rest and half
    // an icon more at each end, which is where it is with room made for the
    // app. Not the shelf as it is drawn: that grows for an app over it, and
    // would change whether the app is over it.
    readonly property rect dropRect: Qt.rect((width - restWidth - step) / 2 - padding, shelfRect.y,
                                             restWidth + step + 2 * padding, shelfHeight)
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
    property real grow: hover.hovered && !moving && landingKey === "" ? 1 : 0
    property real pointer: 0
    // The app under the pointer, whose name shows: -1 for none.
    readonly property int hoveredIndex: {
        if (!hover.hovered || moving || landingKey !== "")
            return -1;
        return indexAt(pointer + width / 2);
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
    // An app is dragged; where to says dragPoint. Then let go: at a place
    // among the pinned apps, or off the shelf. Last, letDown: the apps are
    // in their new places.
    signal dragStarted
    signal dragMoved
    signal placed(string key, int position)
    signal takenOut(string key)
    signal letDown(string key)

    function indexOf(key: string): int {
        for (let i = 0; i < icons.count; i++) {
            const slot = icons.itemAt(i) as DockSlot;
            if (slot && slot.key === key)
                return i;
        }
        return -1;
    }

    // The app at x, in the shelf's coordinates, or -1.
    function indexAt(x: real): int {
        for (let i = 0; i < icons.count; i++) {
            const slot = icons.itemAt(i) as DockSlot;
            if (slot && x >= row.x + slot.x + slot.iconLeft - spacing / 2 && x < row.x + slot.x + slot.width + spacing / 2)
                return i;
        }
        return -1;
    }

    // The middle of an app's icon at rest, in the shelf's coordinates.
    function iconCentre(index: int): point {
        return Qt.point(width / 2 + restCentre(index), headroom + padding + iconSize / 2);
    }

    // How far an app makes room for the one that is moved.
    function shiftOf(index: int): real {
        if (!moving || index === movingIndex)
            return 0;
        const other = index - (movingIndex >= 0 && index > movingIndex ? 1 : 0);
        return (other + (gapAt >= 0 && other >= gapAt ? 1 : 0) - index) * step - extra * step / 2;
    }

    function startDrag(from: point, at: point) {
        const index = from.y >= headroom - (grownSize - iconSize) ? indexAt(from.x) : -1;
        const slot = index >= 0 ? icons.itemAt(index) as DockSlot : null;
        if (!slot || !shown || dropTarget || landingKey !== "")
            return;
        dragName = slot.name;
        dragIcon = slot.iconName;
        dragPoint = at;
        overShelf = true;
        dragKey = slot.key;
        dragStarted();
        dragTo(at);
    }

    function dragTo(at: point) {
        if (dragKey === "")
            return;
        dragPoint = at;
        // A little beyond the shelf is still on it.
        overShelf = at.y > headroom - iconSize / 2 && Math.abs(at.x - width / 2) < restWidth / 2 + padding + step;
        dragMoved();
    }

    function endDrag(cancelled: bool) {
        if (dragKey === "")
            return;
        const key = dragKey;
        settling = true;
        if (carried)
            landingKey = key;
        if (!cancelled && overShelf && !stays && gapAt >= 0)
            placed(key, gapAt);
        else if (!cancelled && !overShelf && dragPinned)
            takenOut(key);
        dragKey = "";
        Qt.callLater(settle, key);
        if (front)
            hideAfter(hideDelay);
    }

    // The app from the home screen over it is let go here.
    function accept(key: string) {
        settling = true;
        placed(key, gapAt);
        Qt.callLater(settle, "");
    }

    function settle(key: string) {
        row.forceLayout();
        settling = false;
        if (key !== "")
            letDown(key);
    }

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
        revealed = front && mode !== DockShelf.Rest && (hover.hovered || held || dragKey !== "");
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
            if (!hover.hovered && !shelf.held && shelf.dragKey === "" && shelf.landingKey === "")
                shelf.revealed = false;
        }
    }

    Behavior on grow {
        NumberAnimation {
            duration: Theme.motion.fast
            easing.type: Theme.motion.easeOut
        }
    }

    Behavior on spread {
        enabled: !shelf.settling

        NumberAnimation {
            duration: Theme.motion.fast
            easing.type: Theme.motion.easeOut
        }
    }

    // Takes an app off its place once it has moved a little: a tap and a
    // press that is held are the icon's own. Only while arranging: otherwise
    // a finger that swipes up from the bottom would take one along.
    DragHandler {
        id: dragging

        property bool cancelled: false

        function end() {
            shelf.endDrag(cancelled);
        }

        target: null
        enabled: shelf.arranging
        acceptedButtons: Qt.LeftButton
        onActiveChanged: {
            if (active) {
                cancelled = false;
                shelf.startDrag(centroid.pressPosition, centroid.position);
            } else {
                // A moment later: whether it was cancelled comes after this.
                Qt.callLater(end);
            }
        }
        onCentroidChanged: {
            if (active)
                shelf.dragTo(centroid.position);
        }
        onCanceled: cancelled = true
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
        y: (shelf.front ? shelf.mode === DockShelf.Hide : shelf.away) && !shelf.shown && !Theme.reduceMotion ? shelf.hiddenOffset : 0
        opacity: shelf.shown ? 1 : 0
        visible: (shelf.shown || opacity > 0) && !shelf.replaced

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

        // Among the apps the shelf casts a little shadow, to stand off them.
        Rectangle {
            x: pill.x
            y: pill.y + 2
            width: pill.width
            height: pill.height
            radius: pill.radius
            color: Theme.color.shadow
            visible: shelf.solid
        }

        MaterialRect {
            id: pill

            x: row.x - shelf.padding - shelf.spread / 2
            y: shelf.headroom
            width: row.width + 2 * shelf.padding + shelf.spread
            height: shelf.shelfHeight
            radius: Math.round(height * 0.3)
            material: shelf.solid ? Theme.material.thick : Theme.material.thin

            // At rest, an app coming or going: the shelf glides to its new
            // width with the icons. Under the pointer it follows them at once.
            Behavior on width {
                enabled: shelf.grow === 0 && !shelf.settling && shelf.spread === 0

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
            move: shelf.grow === 0 && !shelf.settling ? slide : null

            Behavior on x {
                enabled: shelf.grow === 0 && !shelf.settling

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
                    shift: shelf.shiftOf(index)
                    dividerShift: index === shelf.movingIndex && shelf.gapAt >= 0 && !shelf.stays ? shelf.step : 0
                    lifted: shelf.carried && (key === shelf.dragKey || key === shelf.landingKey)
                            || shelf.dropTarget && key === shelf.dropKey
                    glides: !shelf.settling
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
