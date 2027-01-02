// An open folder: its name and its apps on a card over the dimmed screen, in
// front of the apps' windows (HomeFolder has the window it is in). A tap on
// an app starts it; a tap beside the card, or Escape, closes the folder.
// While the icons are arranged, the name can be changed, and the apps can be
// dragged to another place in the folder, out of the card onto the page, or
// onto the dock.
//
// It fades in and out, as the dock does over windows. Fading in waits until
// the window it is in can be seen (ready), and a moment for the apps'
// pictures. Meanwhile it is drawn already, too faint to be seen, so that the
// first frames of the fade have nothing left to prepare.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

Item {
    id: view
    objectName: "folder"

    // From the home screen: the grid's sizes, whether the icons are being
    // arranged, and the page shown (where an app taken out goes).
    property int iconSize: 60
    // The apps' icons on the card: larger than on the page, in cells as big.
    readonly property int appSize: Math.round(iconSize * 1.25)
    property real stepX: 110
    property real stepY: 110
    property bool editing: false
    property int page: 0
    // The folder's icon on the home screen, while it is open.
    property HomeCell cell: null
    readonly property string folderKey: cell ? cell.key : ""
    readonly property int columns: Math.max(3, Math.min(4, Math.ceil(Math.sqrt(apps.count))))
    readonly property int rowsShown: Math.max(1, Math.min(Math.ceil(apps.count / columns),
                                                          Math.floor(height * 0.6 / stepY)))
    property Item dragItem: null
    property int dragFrom: -1
    // Where the dragged app's icon is, here, and whether it is over the dock.
    property point carriedAt: Qt.point(0, 0)
    property bool overDock: false
    property bool outside: false
    // Whether the window it is in can be seen.
    property bool ready: true
    // Whether it is on the screen: open, or still fading away.
    readonly property bool shown: cell !== null || opacity > 0
    // Whether every app has its picture: a letter that turns into one would
    // flicker.
    readonly property bool loaded: {
        for (let i = 0; i < icons.count; i++) {
            if (!(appAt(i)?.loaded ?? true))
                return false;
        }
        return true;
    }
    // The longest to wait for them, in milliseconds.
    property int patience: 250
    property bool waited: false
    // It has everything to come in, and has begun to: it stays until it is
    // closed.
    readonly property bool due: cell !== null && ready && (loaded || waited)
    property bool showing: false

    signal launched(string desktopId)
    signal menuRequested(string desktopId, rect icon)
    signal editingRequested
    // An app is dragged, to there; let go over the dock.
    signal appMoved(string desktopId, point at)
    signal droppedOnDock(string desktopId)

    function appAt(index: int): var {
        return icons.itemAt(index);
    }

    function open(folder: HomeCell) {
        console.debug(log, "folder: open " + folder.name);
        waited = false;
        outside = false;
        waiting.restart();
        sync(folder);
        cell = folder;
        title.text = folder.name;
        list.contentY = 0;
        forceActiveFocus();
        // Also where it was the last time: a test that opens it asks.
        Qt.callLater(card.sayPlace);
    }

    function close() {
        if (title.activeFocus) {
            rename();
            title.focus = false;
        }
        // Closed while an app is dragged, for something else that opens: the
        // app stays in the folder.
        dragItem = null;
        dragFrom = -1;
        cell = null;
    }

    function fadeTo(to: real) {
        fading.to = to;
        fading.restart();
    }

    function rename() {
        if (cell && title.text.trim() !== "" && title.text !== cell.name) {
            HomeLayout.renameFolder(folderKey, title.text);
            HomeLayout.commit();
        }
        title.text = cell ? cell.name : "";
    }

    // The folder's apps, kept in a model of its own so that a drag moves
    // the icons instead of making them again; the same order as the
    // layout's after each drop.
    function sync(folder: HomeCell) {
        const list = folder ? folder.apps : [];
        let same = list.length === apps.count;
        for (let i = 0; same && i < list.length; ++i)
            same = apps.get(i).desktopId === list[i].desktopId && apps.get(i).name === list[i].name
                   && apps.get(i).iconName === list[i].iconName;
        if (same)
            return;
        apps.clear();
        for (const app of list)
            apps.append({ desktopId: app.desktopId, name: app.name, iconName: app.iconName });
    }

    function startDrag(item: Item, index: int) {
        if (!editing)
            editingRequested();
        dragItem = item;
        dragFrom = index;
    }

    function dragTo(item: Item, index: int, at: point) {
        appMoved(apps.get(index).desktopId, view.mapFromItem(null, at));
        outside = !card.contains(card.mapFromItem(null, at));
        const inside = list.mapFromItem(null, at);
        const column = Math.max(0, Math.min(columns - 1, Math.floor(inside.x / stepX)));
        const row = Math.max(0, Math.floor(inside.y / stepY));
        const to = Math.min(apps.count - 1, row * columns + column);
        if (to !== index && card.contains(card.mapFromItem(null, at)))
            apps.move(index, to, 1);
    }

    function drop(item: Item, index: int, desktopId: string, at: point) {
        if (overDock && !card.contains(card.mapFromItem(null, at))) {
            // The dock takes it while there is still room for it there.
            droppedOnDock(desktopId);
            close();
            return;
        }
        dragItem = null;
        if (!card.contains(card.mapFromItem(null, at))) {
            // Out of the card: onto the page, at its end.
            const key = folderKey;
            close();
            HomeLayout.takeOutOfFolder(key, desktopId, page, -1);
            HomeLayout.commit();
            return;
        }
        if (dragFrom >= 0 && index !== dragFrom) {
            HomeLayout.moveInFolder(folderKey, dragFrom, index);
            HomeLayout.commit();
        }
        dragFrom = -1;
    }

    // It takes taps as soon as it opens, and none while it fades away.
    visible: shown
    enabled: cell !== null
    opacity: 0

    onCellChanged: {
        if (cell) {
            // Drawn, and not to be seen: Qt Quick leaves out what is fainter
            // than 0.001.
            if (opacity === 0)
                opacity = 0.002;
        } else if (showing) {
            showing = false;
        } else {
            // Closed before it came in.
            opacity = 0;
        }
    }
    onDueChanged: {
        if (due)
            showing = true;
    }
    onShowingChanged: fadeTo(showing ? 1 : 0)

    // Escape leaves the name as it was first, and closes the folder then.
    Keys.onEscapePressed: {
        if (title.activeFocus) {
            title.text = cell ? cell.name : "";
            forceActiveFocus();
        } else {
            close();
        }
    }

    NumberAnimation {
        id: fading

        target: view
        property: "opacity"
        duration: Theme.motion.fade
    }

    Timer {
        id: waiting

        interval: view.patience
        onTriggered: view.waited = true
    }

    Connections {
        target: view.cell

        function onAppsChanged() {
            view.sync(view.cell);
        }
        function onNameChanged() {
            if (!title.activeFocus && view.cell)
                title.text = view.cell.name;
        }
    }

    LoggingCategory {
        id: log

        name: "mfruit.shell.home"
        defaultLogLevel: LoggingCategory.Info
    }

    ListModel {
        id: apps
    }

    // Beside the card: dimmed, and a tap closes the folder, once it is in: the
    // second click of a double click on the folder's icon lands here. A
    // MouseArea, not a TapHandler: a handler would see the taps on the card
    // too.
    Rectangle {
        anchors.fill: parent
        objectName: "scrim"
        color: Theme.color.scrim
        // With an app outside the card, where it can go is not dimmed.
        opacity: view.outside ? 0 : 1

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.motion.fade
            }
        }

        MouseArea {
            anchors.fill: parent
            onClicked: {
                if (view.opacity === 1)
                    view.close();
            }
        }
    }

    MaterialRect {
        id: card
        objectName: "folderCard"

        // For the tests: where it is.
        readonly property string place: Math.round(x) + "," + Math.round(y) + " " + Math.round(width) + "x"
                                        + Math.round(height) + " in " + view.width + "x" + view.height

        function sayPlace() {
            if (view.cell)
                console.debug(log, "folder: card at " + place);
            if (view.cell && apps.count > 0)
                console.debug(log, "folder: first app " + apps.get(0).desktopId + " at "
                                   + Math.round(x + list.x + view.stepX / 2) + ","
                                   + Math.round(y + list.y + Theme.space.xxs + view.appSize / 2));
        }

        onPlaceChanged: Qt.callLater(sayPlace)

        anchors.centerIn: parent
        width: view.columns * view.stepX + 2 * Theme.space.lg
        height: title.height + Theme.space.md + list.height + 2 * Theme.space.lg
        radius: Theme.radius.sheet
        material: Theme.material.thick
        scale: view.showing ? 1 : 0.9

        Behavior on scale {
            Spring {
                preset: Theme.motion.snappy
                epsilon: 0.001
            }
        }

        // Taps on the card stay on the card.
        MouseArea {
            anchors.fill: parent
        }

        TextInput {
            id: title
            objectName: "folderName"

            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.space.lg
            width: Math.min(Math.max(implicitWidth, 2 * Theme.space.xxl), card.width - 2 * Theme.space.lg)
            font: Theme.type.title2.font
            color: Theme.color.label
            selectionColor: Theme.color.selection
            selectedTextColor: Theme.color.label
            horizontalAlignment: TextInput.AlignHCenter
            readOnly: !view.editing
            activeFocusOnPress: view.editing
            selectByMouse: true
            maximumLength: 40
            clip: true
            onEditingFinished: view.rename()
            onAccepted: view.forceActiveFocus()

            Rectangle {
                anchors.top: parent.bottom
                width: parent.width
                height: 1
                color: Theme.color.separator
                visible: view.editing
            }
        }

        Flickable {
            id: list

            x: Theme.space.lg
            y: title.y + title.height + Theme.space.md
            width: view.columns * view.stepX
            height: view.rowsShown * view.stepY
            contentHeight: Math.ceil(apps.count / view.columns) * view.stepY
            clip: true
            interactive: !view.dragItem && contentHeight > height
            boundsBehavior: Flickable.StopAtBounds

            Repeater {
                id: icons

                model: apps

                delegate: Item {
                    id: app

                    required property int index
                    required property string desktopId
                    required property string name
                    required property string iconName
                    readonly property bool dragging: view.dragItem === app
                    readonly property bool loaded: picture.source.toString() === "" || picture.showsPicture
                    property point grab: Qt.point(0, 0)

                    objectName: "folder app " + desktopId

                    function rest() {
                        x = Qt.binding(() => (app.index % view.columns) * view.stepX);
                        y = Qt.binding(() => Math.floor(app.index / view.columns) * view.stepY);
                    }

                    width: view.stepX
                    height: view.stepY
                    x: (index % view.columns) * view.stepX
                    y: Math.floor(index / view.columns) * view.stepY
                    z: dragging ? 2 : 0

                    onDraggingChanged: {
                        if (!dragging)
                            rest();
                    }

                    Behavior on x {
                        enabled: !app.dragging

                        Spring {
                            preset: Theme.motion.smooth
                        }
                    }
                    Behavior on y {
                        enabled: !app.dragging

                        Spring {
                            preset: Theme.motion.smooth
                        }
                    }

                    AppIcon {
                        id: picture
                        objectName: "icon"

                        y: Theme.space.xxs
                        width: app.width
                        enabled: false
                        size: view.appSize
                        source: Icons.url(app.iconName)
                        name: app.name
                        label: app.name
                        // The one that is dragged is drawn over the card.
                        opacity: app.dragging ? 0 : 1
                        scale: appMouse.pressed && !view.editing ? 0.92 : app.dragging ? 1.1 : 1
                    }

                    MouseArea {
                        id: appMouse

                        objectName: "press"

                        property point pressedAt: Qt.point(0, 0)
                        property bool moved: false

                        x: (app.width - width) / 2
                        width: Math.min(app.width, view.appSize + 2 * Theme.space.md)
                        height: view.appSize + Theme.space.xxs + Theme.type.footnote.lineHeight + Theme.space.xxs
                        pressAndHoldInterval: 450
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        preventStealing: view.editing

                        Accessible.role: Accessible.Button
                        Accessible.name: app.name

                        function follow(at: point) {
                            const inside = list.contentItem.mapFromItem(null, at);
                            app.x = inside.x - app.grab.x;
                            app.y = inside.y - app.grab.y;
                            const here = view.mapFromItem(null, at);
                            view.carriedAt = Qt.point(here.x - app.grab.x, here.y - app.grab.y);
                        }

                        onPressed: event => {
                            pressedAt = Qt.point(event.x, event.y);
                            moved = false;
                        }
                        onPressAndHold: event => {
                            if (event.button !== Qt.LeftButton)
                                return;
                            moved = true;
                            app.grab = mapToItem(app, event.x, event.y);
                            follow(mapToItem(null, event.x, event.y));
                            view.startDrag(app, app.index);
                        }
                        onPositionChanged: event => {
                            const at = mapToItem(null, event.x, event.y);
                            if (!app.dragging && view.editing && !moved && pressedButtons & Qt.LeftButton
                                    && Math.hypot(event.x - pressedAt.x, event.y - pressedAt.y) > 10) {
                                moved = true;
                                app.grab = mapToItem(app, pressedAt.x, pressedAt.y);
                                view.startDrag(app, app.index);
                            }
                            if (app.dragging) {
                                follow(at);
                                view.dragTo(app, app.index, at);
                            }
                        }
                        onReleased: event => {
                            if (!app.dragging)
                                return;
                            const id = app.desktopId;
                            const index = app.index;
                            view.drop(app, index, id, mapToItem(null, event.x, event.y));
                        }
                        onCanceled: {
                            if (!app.dragging)
                                return;
                            view.dragItem = null;
                            view.outside = false;
                        }
                        onClicked: event => {
                            if (moved || view.editing)
                                return;
                            if (event.button === Qt.RightButton) {
                                view.menuRequested(app.desktopId, picture.mapToItem(null, (picture.width - view.appSize) / 2, 0,
                                                                                    view.appSize, view.appSize));
                                return;
                            }
                            const id = app.desktopId;
                            if (Apps.launch(id)) {
                                view.launched(id);
                                view.close();
                            }
                        }
                    }
                }
            }
        }
    }

    // The dragged app, over the card and beside it: the list clips.
    AppIcon {
        readonly property var app: view.dragItem

        objectName: "carried"
        x: view.carriedAt.x
        y: view.carriedAt.y + Theme.space.xxs
        width: view.stepX
        size: view.appSize
        source: app ? Icons.url(app.iconName) : ""
        name: app ? app.name : ""
        label: name
        scale: 1.1
        visible: app !== null
        enabled: false
    }
}
