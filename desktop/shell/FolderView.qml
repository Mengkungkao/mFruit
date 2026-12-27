// An open folder: its name and its apps on a card over the home screen,
// which dims. A tap on an app starts it; a tap beside the card closes the
// folder. While the icons are arranged, the name can be changed (the home
// screen takes the keyboard when clicked meanwhile), and the apps can be
// dragged to another place in the folder, or out of the card onto the page.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

Item {
    id: view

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

    signal launched(string desktopId)
    signal editingRequested

    function open(folder: HomeCell) {
        cell = folder;
        sync();
        title.text = folder.name;
        list.contentY = 0;
    }

    function close() {
        if (title.activeFocus) {
            rename();
            title.focus = false;
        }
        cell = null;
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
    function sync() {
        const list = cell ? cell.apps : [];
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
        const inside = list.mapFromItem(null, at);
        const column = Math.max(0, Math.min(columns - 1, Math.floor(inside.x / stepX)));
        const row = Math.max(0, Math.floor(inside.y / stepY));
        const to = Math.min(apps.count - 1, row * columns + column);
        if (to !== index && card.contains(card.mapFromItem(null, at)))
            apps.move(index, to, 1);
    }

    function drop(item: Item, index: int, desktopId: string, at: point) {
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
    visible: cell !== null || opacity > 0
    enabled: cell !== null
    opacity: cell ? 1 : 0

    Behavior on opacity {
        NumberAnimation {
            duration: Theme.motion.fade
        }
    }

    Connections {
        target: view.cell

        function onAppsChanged() {
            view.sync();
        }
        function onNameChanged() {
            if (!title.activeFocus && view.cell)
                title.text = view.cell.name;
        }
    }

    ListModel {
        id: apps
    }

    // Beside the card: dimmed, and a tap closes the folder. A MouseArea, not
    // a TapHandler: a handler would see the taps on the card too.
    Rectangle {
        anchors.fill: parent
        color: Theme.color.scrim

        MouseArea {
            anchors.fill: parent
            onClicked: view.close()
        }
    }

    MaterialRect {
        id: card

        anchors.centerIn: parent
        width: view.columns * view.stepX + 2 * Theme.space.lg
        height: title.height + Theme.space.md + list.height + 2 * Theme.space.lg
        radius: Theme.radius.sheet
        material: Theme.material.regular
        scale: view.cell ? 1 : 0.9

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
            selectByMouse: true
            maximumLength: 40
            clip: true
            onEditingFinished: view.rename()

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
                model: apps

                delegate: Item {
                    id: app

                    required property int index
                    required property string desktopId
                    required property string name
                    required property string iconName
                    readonly property bool dragging: view.dragItem === app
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
                        objectName: "icon"

                        y: Theme.space.xxs
                        width: app.width
                        enabled: false
                        size: view.appSize
                        source: Icons.url(app.iconName)
                        name: app.name
                        label: app.name
                        scale: appMouse.pressed && !view.editing ? 0.92 : app.dragging ? 1.1 : 1
                    }

                    MouseArea {
                        id: appMouse

                        property point pressedAt: Qt.point(0, 0)
                        property bool moved: false

                        x: (app.width - width) / 2
                        width: Math.min(app.width, view.appSize + 2 * Theme.space.md)
                        height: view.appSize + Theme.space.xxs + Theme.type.footnote.lineHeight + Theme.space.xxs
                        pressAndHoldInterval: 450
                        preventStealing: view.editing

                        Accessible.role: Accessible.Button
                        Accessible.name: app.name

                        function follow(at: point) {
                            const inside = list.contentItem.mapFromItem(null, at);
                            app.x = inside.x - app.grab.x;
                            app.y = inside.y - app.grab.y;
                        }

                        onPressed: event => {
                            pressedAt = Qt.point(event.x, event.y);
                            moved = false;
                        }
                        onPressAndHold: event => {
                            moved = true;
                            app.grab = mapToItem(app, event.x, event.y);
                            view.startDrag(app, app.index);
                        }
                        onPositionChanged: event => {
                            const at = mapToItem(null, event.x, event.y);
                            if (!app.dragging && view.editing && !moved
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
                            app.rest();
                        }
                        onCanceled: {
                            if (app.dragging) {
                                view.dragItem = null;
                                app.rest();
                            }
                        }
                        onClicked: {
                            if (moved || view.editing)
                                return;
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
}
