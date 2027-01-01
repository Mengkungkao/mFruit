// One item of the home screen: an app's icon or a folder's, where its page
// and slot put it. It tells the home screen when it is tapped and dragged;
// the home screen moves it meanwhile and puts it back with rest().
//
// A tap: activated. Press and hold (or, while arranging, press and move):
// dragStarted, then dragMoved, then dropped. Points are in the window's
// coordinates; grab is where the icon was taken, in its own.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

Item {
    id: cell

    // From HomeLayout.
    required property int index
    required property string key
    required property bool folder
    required property string desktopId
    required property string name
    required property string iconName
    required property int page
    required property int slot
    required property var apps

    // From the home screen.
    property int iconSize: 60
    // What the wallpaper is, behind the name.
    property int backing: HomeLabel.Gradient
    // Where its page and slot put it, in the pages' coordinates.
    property real homeX: 0
    property real homeY: 0
    property bool editing: false
    property bool animate: false
    // The app being dragged would make a folder with it.
    property bool folderTarget: false
    property bool dragging: false
    property point grab: Qt.point(0, 0)
    // Whether its icon, or its folder's icons, have their pictures; until
    // then an icon shows a letter.
    readonly property bool loaded: folder ? folderIcon.loaded
                                          : appIcon.source.toString() === "" || appIcon.showsPicture

    signal activated
    signal dragStarted(point grab, point at)
    signal dragMoved(point at)
    signal dropped
    // A right click on an app; its icon, in the window's coordinates.
    signal menuRequested(rect icon)

    // Back to its slot, gliding there from where it was dropped.
    function rest() {
        x = Qt.binding(() => cell.homeX);
        y = Qt.binding(() => cell.homeY);
    }

    objectName: "cell " + key
    x: homeX
    y: homeY
    z: dragging ? 2 : 0

    Behavior on x {
        enabled: cell.animate && !cell.dragging

        Spring {
            preset: Theme.motion.smooth
        }
    }
    Behavior on y {
        enabled: cell.animate && !cell.dragging

        Spring {
            preset: Theme.motion.smooth
        }
    }

    Item {
        id: visual

        y: Theme.space.xxs
        width: cell.width
        height: cell.iconSize + Theme.space.xxs + Theme.type.footnote.lineHeight
        transformOrigin: Item.Top
        scale: cell.dragging ? 1.1 : cell.folderTarget ? 1.15 : mouse.pressed && !cell.editing ? 0.92 : 1
        opacity: cell.dragging ? 0.85 : 1

        Behavior on scale {
            Spring {
                preset: Theme.motion.snappy
                epsilon: 0.001
            }
        }

        // The icons jiggle while they can be arranged.
        SequentialAnimation on rotation {
            running: cell.editing && !cell.dragging && !Theme.reduceMotion
            loops: Animation.Infinite
            onRunningChanged: if (!running) visual.rotation = 0

            NumberAnimation {
                to: -2
                duration: 110 + cell.index % 4 * 15
                easing.type: Easing.InOutSine
            }
            NumberAnimation {
                to: 2
                duration: 220 + cell.index % 4 * 30
                easing.type: Easing.InOutSine
            }
            NumberAnimation {
                to: 0
                duration: 110 + cell.index % 4 * 15
                easing.type: Easing.InOutSine
            }
        }

        // Where a folder would be made.
        Rectangle {
            x: (visual.width - width) / 2
            y: -Theme.space.xs
            width: cell.iconSize + 2 * Theme.space.xs
            height: width
            radius: Math.round(width * 0.26)
            color: Theme.color.fill
            visible: cell.folderTarget
        }

        AppIcon {
            id: appIcon

            width: visual.width
            visible: !cell.folder
            enabled: false
            size: cell.iconSize
            source: Icons.url(cell.iconName)
            name: cell.name
        }

        FolderIcon {
            id: folderIcon

            width: visual.width
            visible: cell.folder
            size: cell.iconSize
            apps: cell.apps
        }

        HomeLabel {
            objectName: "name"

            y: cell.iconSize + Theme.space.xxs
            width: visual.width
            backing: cell.backing
            text: cell.name
        }
    }

    MouseArea {
        id: mouse

        property point pressedAt: Qt.point(0, 0)
        property bool moved: false

        // The icon and its name take the taps; the gaps between are the
        // page's, for swipes and for a long press on an empty spot.
        x: (cell.width - width) / 2
        y: visual.y
        width: Math.min(cell.width, cell.iconSize + 2 * Theme.space.md)
        height: visual.height
        pressAndHoldInterval: 450
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        preventStealing: cell.editing || cell.dragging

        Accessible.role: Accessible.Button
        Accessible.name: cell.name
        Accessible.onPressAction: cell.activated()

        onPressed: event => {
            pressedAt = Qt.point(event.x, event.y);
            moved = false;
        }
        onPressAndHold: event => {
            if (event.button !== Qt.LeftButton)
                return;
            moved = true;
            cell.dragStarted(mapToItem(cell, event.x, event.y), mapToItem(null, event.x, event.y));
        }
        onPositionChanged: event => {
            if (cell.dragging) {
                cell.dragMoved(mapToItem(null, event.x, event.y));
            } else if (cell.editing && !moved && pressedButtons & Qt.LeftButton
                       && Math.hypot(event.x - pressedAt.x, event.y - pressedAt.y) > 10) {
                moved = true;
                cell.dragStarted(mapToItem(cell, pressedAt.x, pressedAt.y), mapToItem(null, event.x, event.y));
            }
        }
        onReleased: if (cell.dragging) cell.dropped()
        onCanceled: if (cell.dragging) cell.dropped()
        onClicked: event => {
            if (event.button === Qt.RightButton) {
                if (!cell.folder && !cell.editing)
                    cell.menuRequested(visual.mapToItem(null, (visual.width - cell.iconSize) / 2, 0, cell.iconSize, cell.iconSize));
            } else if (!moved) {
                cell.activated();
            }
        }
    }
}
