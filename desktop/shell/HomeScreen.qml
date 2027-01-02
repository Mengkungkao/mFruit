// The home screen: the apps and folders of HomeLayout on pages of a grid,
// between the status bar and the dock, with a Search pill under the grid.
//
// Swipe, or turn the mouse wheel, for the other pages. A tap starts an app
// or opens a folder. Press and hold an icon (or an empty spot) to arrange:
// the icons jiggle and can be dragged to another place, to the edge of the
// screen for the page beside, or onto another app to make a folder (or onto
// a folder to put it in), or onto the dock to have it there. A right click on
// an app asks for its menu. Done, or a tap on an empty spot, ends it. The
// layout is saved when each drag ends.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell
import "sizes.js" as Sizes

Item {
    id: home

    // Kept free at the top and the bottom: the status bar and the dock.
    property int topInset: 0
    property int bottomInset: 0
    // What the wallpaper is, behind the names and the Search pill.
    property int backing: HomeLabel.Gradient
    // Arranging: icons jiggle and can be dragged.
    property bool editing: false
    readonly property int currentPage: pager.page
    // The folder that is open, by key, or "".
    readonly property string openFolder: folderView.folderKey
    // For the tests: where the icons are.
    readonly property string place: "grid " + columns + "x" + rows + " at " + gridLeft + "," + gridTop + ", cells "
                                    + stepX.toFixed(1) + "x" + stepY.toFixed(1) + ", icons " + iconSize
    // Where an open folder shows: in a window in front of the apps
    // (HomeFolder), which may take a moment to come (folderReady), or
    // without one over the home screen.
    property Item folderLayer: null
    property bool folderReady: true
    // Whether a folder is open, or still fading away.
    readonly property bool folderShown: folderView.shown

    // The icon being dragged, and where the pointer is, in home's
    // coordinates.
    property HomeCell dragItem: null
    property point pointer: Qt.point(0, 0)
    // The item the dragged app would make a folder with, when dropped.
    property string folderTarget: ""
    // Where the dock is, in home's coordinates, and whether the dragged app
    // would be added to it, when dropped. A folder would not.
    property rect dockArea: Qt.rect(0, 0, 0, 0)
    readonly property string dockKey: folderApp !== "" ? folderApp : dragItem && !dragItem.folder ? dragItem.desktopId : ""
    // An app that is dragged from the open folder.
    property string folderApp: ""
    readonly property bool overDock: dockKey !== ""
                                     && pointer.x >= dockArea.x && pointer.x < dockArea.x + dockArea.width
                                     && pointer.y >= dockArea.y && pointer.y < dockArea.y + dockArea.height
    // The dragged app, unless it is a folder, where its cell is, and whether
    // its icon reaches the dock. That is over the home screen, so HomeDrag
    // draws the app there, once it can (carriedDrawn).
    readonly property HomeCell carriedApp: dragItem && !dragItem.folder ? dragItem : null
    readonly property point carriedAt: carriedApp ? Qt.point(pointer.x - carriedApp.grab.x, pointer.y - carriedApp.grab.y)
                                                  : Qt.point(0, 0)
    readonly property bool carriedInFront: {
        if (!carriedApp || dockArea.width <= 0)
            return false;
        // As HomeCell draws it: its name under the icon, a little larger.
        const x = carriedAt.x + stepX / 2, y = carriedAt.y + Theme.space.xxs;
        return x + stepX * 0.55 > dockArea.x && x - stepX * 0.55 < dockArea.x + dockArea.width
               && y + stepY * 1.1 > dockArea.y && y < dockArea.y + dockArea.height;
    }
    property bool carriedDrawn: false
    // An app from the dock is over the home screen, and where; the slot it
    // would have on the page that shows, or -1. The icons from there on make
    // room for it.
    property bool incoming: false
    property point incomingPoint: Qt.point(0, 0)
    readonly property int incomingSlot: !incoming ? -1
        : Math.min(Math.max(0, Math.min(rows - 1, Math.floor((incomingPoint.y - gridTop) / stepY))) * columns
                   + Math.max(0, Math.min(columns - 1, Math.floor((incomingPoint.x - gridLeft) / stepX))),
                   HomeLayout.itemCount(pager.page), HomeLayout.capacity - 1)
    onIncomingPointChanged: turnAtEdge()
    onIncomingChanged: turnAtEdge()
    // The app that is on its way to its slot, which is empty until then.
    property string arriving: ""
    // Whether every icon has its picture.
    readonly property bool loaded: {
        for (let i = 0; i < cells.count; i++) {
            const cell = cells.itemAt(i) as HomeCell;
            if (cell && !cell.loaded)
                return false;
        }
        return true;
    }
    // Moves animate once the first layout is in place.
    property bool animate: false

    signal searchRequested
    // An app let go over the dock, which takes it, where the pointer is.
    signal droppedOnDock(string desktopId)
    signal launched(string desktopId)
    // An app's menu, at its icon in the window's coordinates.
    signal menuRequested(string desktopId, rect icon)

    // Times the size for the screen, as chosen on Settings' Desktop & Dock
    // page.
    property real iconScale: 1

    // The grid. At first icons are as big as in the dock (sizes.js): 56 pixels on a
    // 1080-line screen, from 40 to 72; the cells spread over the space
    // between the status bar and the Search pill, up to 8 columns and 7 rows.
    readonly property int iconSize: Math.round(Sizes.appIcon(width, height) * iconScale)
    // Under small icons the names keep their room.
    readonly property int cellWidth: Math.round(Math.max(40, iconSize) * 1.9)
    readonly property int cellHeight: iconSize + Theme.space.xxs + Theme.type.footnote.lineHeight + Theme.space.lg
    readonly property int pillHeight: 36
    readonly property int gridTop: topInset + Theme.space.xl
    readonly property int gridBottom: height - bottomInset - pillHeight - 2 * Theme.space.md
    readonly property int columns: Math.max(3, Math.min(8, Math.floor((width - 2 * Theme.space.xxl) / cellWidth)))
    readonly property int rows: Math.max(2, Math.min(7, Math.floor((gridBottom - gridTop) / cellHeight)))
    readonly property real stepX: Math.min(cellWidth * 1.4, (width - 2 * Theme.space.xxl) / columns)
    readonly property real stepY: Math.max(cellHeight, Math.min(cellHeight * 1.25, (gridBottom - gridTop) / rows))
    readonly property real gridLeft: Math.round((width - columns * stepX) / 2)

    function cellX(page: int, slot: int): real {
        return page * width + gridLeft + (slot % columns) * stepX;
    }
    function cellY(slot: int): real {
        return gridTop + Math.floor(slot / columns) * stepY;
    }

    // A cell's place in the order of slots, with room for an app from the
    // dock: past the page's last slot is the next page's first.
    function placeOf(page: int, slot: int): int {
        return page * HomeLayout.capacity + slot + (incomingSlot >= 0 && page === pager.page && slot >= incomingSlot ? 1 : 0);
    }

    // An app from the dock is let go here: it leaves the dock for the slot
    // that waits for it. Returns the middle of its icon there, or null.
    function receive(desktopId: string): var {
        const slot = incomingSlot;
        if (slot < 0)
            return null;
        const page = pager.page;
        animate = false;
        const key = HomeLayout.takeFromDock(desktopId, page, slot);
        if (key !== "")
            HomeLayout.commit();
        incoming = false;
        animate = true;
        console.debug(log, "home: " + desktopId + " from the dock");
        return key === "" ? null : Qt.point(cellX(0, slot) + stepX / 2, cellY(slot) + Theme.space.xxs + iconSize / 2);
    }

    // Shows a page, sliding to it unless told not to.
    function goTo(page: int, slide: bool) {
        page = Math.max(0, Math.min(pager.pages - 1, page));
        pager.page = page;
        sliding.stop();
        if (slide && Theme.motion.medium > 0 && pager.width > 0) {
            sliding.to = page * pager.width;
            sliding.start();
        } else {
            pager.contentX = page * pager.width;
        }
    }

    // A swipe ended: on to the page beside if it went far or fast enough.
    function settle(velocity: real) {
        if (pager.width <= 0)
            return;
        const moved = pager.contentX / pager.width - pager.page;
        let page = pager.page;
        if ((velocity > 300 && moved > 0) || moved > 0.3)
            page += 1;
        else if ((velocity < -300 && moved < 0) || moved < -0.3)
            page -= 1;
        goTo(page, true);
    }

    // The wheel or a touchpad: a page per notch, one turn at a time.
    property real wheelTurned: 0
    function turn(event) {
        event.accepted = true;
        if (wheelPause.running)
            return;
        const dx = event.angleDelta.x, dy = event.angleDelta.y;
        wheelTurned += Math.abs(dx) > Math.abs(dy) ? dx : dy;
        if (Math.abs(wheelTurned) < 120)
            return;
        goTo(pager.page + (wheelTurned < 0 ? 1 : -1), true);
        wheelTurned = 0;
        wheelPause.start();
    }

    function activate(cell: HomeCell) {
        if (cell.folder) {
            folderView.open(cell);
        } else if (!editing) {
            const started = Date.now();
            if (Apps.launch(cell.desktopId)) {
                console.debug(log, "home: started " + cell.desktopId + " in " + (Date.now() - started) + " ms");
                launched(cell.desktopId);
            }
        }
    }

    function sayPlace() {
        console.debug(log, "home: " + place);
    }

    function closeFolder() {
        folderView.close();
    }

    function startDrag(cell: HomeCell, grab: point, at: point) {
        editing = true;
        dragItem = cell;
        cell.grab = grab;
        cell.dragging = true;
        pointer = mapFromItem(null, at);
        follow();
        console.debug(log, "home: dragging " + cell.key);
    }

    function dragTo(at: point) {
        if (!dragItem)
            return;
        pointer = mapFromItem(null, at);
        follow();
        aim();
    }

    // The dragged icon under the pointer, on whichever page shows.
    function follow() {
        const cell = dragItem;
        if (!cell)
            return;
        cell.x = pager.contentX + pointer.x - cell.grab.x;
        cell.y = pointer.y - cell.grab.y;
    }

    // Held at a side of the screen, the page beside comes.
    function atEdge(x: real): bool {
        const edge = Math.max(24, Math.round(iconSize * 0.4));
        const direction = x < edge && pager.page > 0 ? -1 : x > width - edge && pager.page < pager.pages - 1 ? 1 : 0;
        if (direction === 0) {
            edgeWait.stop();
        } else if (!edgeWait.running || edgeWait.direction !== direction) {
            edgeWait.direction = direction;
            edgeWait.restart();
        }
        return direction !== 0;
    }

    function turnAtEdge() {
        if (incoming)
            atEdge(incomingPoint.x);
        else if (!dragItem)
            edgeWait.stop();
    }

    // Where the dragged icon would go: a slot, a folder, or the page beside.
    property string hoverKey: ""
    property int hoverSlot: -1
    function hover(key: string, slot: int) {
        if (key === hoverKey && slot === hoverSlot)
            return;
        hoverKey = key;
        hoverSlot = slot;
        folderTarget = "";
        if (key === "" && slot < 0) {
            hovering.stop();
            return;
        }
        hovering.interval = key !== "" ? 450 : 180;
        hovering.restart();
    }

    function aim() {
        const cell = dragItem;
        if (!cell)
            return;
        if (overDock) {
            edgeWait.stop();
            hover("", -1);
            return;
        }
        if (atEdge(pointer.x)) {
            hover("", -1);
            return;
        }
        const column = Math.max(0, Math.min(columns - 1, Math.floor((pointer.x - gridLeft) / stepX)));
        const row = Math.max(0, Math.min(rows - 1, Math.floor((pointer.y - gridTop) / stepY)));
        const slot = row * columns + column;
        const other = HomeLayout.keyAt(pager.page, slot);
        // Over the middle of another icon: a folder with it (apps only).
        const middleX = gridLeft + column * stepX + stepX / 2;
        const middleY = gridTop + row * stepY + Theme.space.xxs + iconSize / 2;
        const middle = Math.abs(pointer.x - middleX) < iconSize * 0.35 && Math.abs(pointer.y - middleY) < iconSize * 0.35;
        if (middle && other !== "" && other !== cell.key && !cell.folder) {
            hover(other, -1);
            return;
        }
        // Elsewhere: that slot, or the end of the page past its last icon.
        const count = HomeLayout.itemCount(pager.page);
        const last = cell.page === pager.page ? count - 1 : count;
        hover("", Math.min(slot, last));
    }

    function drop() {
        const cell = dragItem;
        if (!cell)
            return;
        edgeWait.stop();
        const key = cell.key;
        const onto = folderTarget;
        const forDock = overDock ? cell.desktopId : "";
        // It leaves the home screen, and its delegate goes, but not before
        // this is done.
        if (forDock !== "")
            droppedOnDock(forDock);
        const slot = hovering.running && hoverKey === "" ? hoverSlot : -1;
        hovering.stop();
        hover("", -1);
        folderTarget = "";
        dragItem = null;
        cell.dragging = false;
        let gone = false;
        if (forDock !== "") {
            gone = true;
        } else if (onto !== "") {
            // The dragged app's row goes, and its delegate with it.
            gone = HomeLayout.isFolder(onto) ? HomeLayout.addToFolder(key, onto)
                                             : HomeLayout.makeFolder(key, onto) !== "";
        } else if (slot >= 0) {
            HomeLayout.move(key, pager.page, slot);
        }
        // Pages left empty go; nothing jumps meanwhile.
        animate = false;
        HomeLayout.commit();
        goTo(gone ? Math.min(pager.page, HomeLayout.pageCount - 1) : HomeLayout.pageOf(key), false);
        animate = true;
        if (!gone) {
            dragItem = cell;
            follow();
            dragItem = null;
            cell.rest();
        }
        console.debug(log, "home: dropped " + key + (forDock !== "" ? " on the dock" : onto !== "" ? " on " + onto : ""));
    }

    // Size the pages: the layout holds as many per page as the grid shows,
    // here and on the other screens' home screens.
    readonly property int capacity: width > 0 && height > 0 ? columns * rows : 0

    onCapacityChanged: HomeLayout.fit(home, capacity)

    LoggingCategory {
        id: log

        name: "mfruit.shell.home"
        defaultLogLevel: LoggingCategory.Info
    }

    onEditingChanged: {
        if (!editing && dragItem)
            drop();
        console.debug(log, "home: " + (editing ? "arranging" : "done arranging"));
    }
    onWidthChanged: goTo(pager.page, false)
    onPlaceChanged: Qt.callLater(sayPlace)

    Flickable {
        id: pager

        // The page shown; while an icon is dragged, one more to drop it on.
        property int page: 0
        readonly property int pages: Math.max(1, HomeLayout.pageCount + (home.dragItem || home.incoming ? 1 : 0))

        anchors.fill: parent
        contentWidth: width * pages
        contentHeight: height
        flickableDirection: Flickable.HorizontalFlick
        boundsBehavior: Flickable.StopAtBounds
        interactive: !home.editing
        pressDelay: 0

        onDraggingChanged: dragging ? sliding.stop() : home.settle(horizontalVelocity)
        // Pages snap: the swipe's own glide is not wanted.
        onFlickStarted: cancelFlick()
        onContentXChanged: home.follow()
        onPagesChanged: {
            if (page >= pages)
                home.goTo(pages - 1, true);
            // There may be a page beside it only now.
            home.turnAtEdge();
        }

        NumberAnimation {
            id: sliding

            target: pager
            property: "contentX"
            duration: Theme.motion.medium
            easing.type: Easing.OutCubic
        }

        // An empty spot: a tap ends arranging, a long press starts it. A
        // MouseArea under the icons, not a TapHandler: a handler would see
        // the taps on the icons too.
        MouseArea {
            width: pager.contentWidth
            height: pager.height
            pressAndHoldInterval: 450
            onClicked: home.editing = false
            onPressAndHold: home.editing = true
        }

        WheelHandler {
            target: null
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onWheel: event => home.turn(event)
        }

        Repeater {
            id: cells

            model: HomeLayout

            delegate: HomeCell {
                id: cell

                width: home.stepX
                height: home.stepY
                iconSize: home.iconSize
                backing: home.backing
                readonly property int place: home.placeOf(cell.page, cell.slot)

                homeX: home.cellX(Math.floor(place / HomeLayout.capacity), place % HomeLayout.capacity)
                homeY: home.cellY(place % HomeLayout.capacity)
                opacity: home.arriving !== "" && cell.desktopId === home.arriving
                         || home.carriedApp === cell && home.carriedInFront && home.carriedDrawn ? 0 : 1
                editing: home.editing
                animate: home.animate
                folderTarget: home.folderTarget === cell.key

                onActivated: home.activate(cell)
                onDragStarted: (grab, at) => home.startDrag(cell, grab, at)
                onDragMoved: at => home.dragTo(at)
                onDropped: home.drop()
                onMenuRequested: icon => home.menuRequested(cell.desktopId, icon)
            }
        }
    }

    // While arranging: Done, beside the pill, at the grid's right edge.
    Rectangle {
        objectName: "done"

        x: home.gridLeft + home.columns * home.stepX - width - (home.stepX - home.iconSize) / 2
        y: pill.y
        width: doneLabel.implicitWidth + 2 * Theme.space.md
        height: home.pillHeight
        radius: height / 2
        color: Theme.color.accent
        visible: home.editing

        Accessible.role: Accessible.Button
        Accessible.name: doneLabel.text
        Accessible.onPressAction: home.editing = false

        Label {
            id: doneLabel

            anchors.centerIn: parent
            textStyle: Theme.type.subheadline
            emphasized: true
            color: Theme.color.accentLabel
            text: qsTr("Done")
        }

        TapHandler {
            onTapped: home.editing = false
        }
    }

    // Under the grid: Search, which turns into the page dots while pages
    // move or the icons are arranged.
    Rectangle {
        id: pill
        objectName: "searchPill"

        // Pages move, or the icons are arranged: the dots show, and stay a
        // moment after.
        readonly property bool paging: pager.dragging || sliding.running || home.editing
        readonly property bool dots: HomeLayout.pageCount > 1 && (paging || dotsShown.running)

        anchors.horizontalCenter: parent.horizontalCenter
        y: home.height - home.bottomInset - Theme.space.md - height
        height: home.pillHeight
        width: (dots ? pageDots.width : searchLabel.width) + 2 * Theme.space.md
        radius: height / 2
        // On a photo, which may be light or dark there: white on a shade.
        color: onPhoto ? "#59000000" : Theme.color.secondaryFill

        readonly property bool onPhoto: home.backing === HomeLabel.Photo
        readonly property color textColor: onPhoto ? "#ffffff" : Theme.color.secondaryLabel

        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Search")
        Accessible.onPressAction: home.searchRequested()

        Behavior on width {
            Spring {
                preset: Theme.motion.snappy
            }
        }

        onPagingChanged: if (!paging) dotsShown.restart()

        Row {
            id: searchLabel

            anchors.centerIn: parent
            spacing: Theme.space.xxs
            opacity: pill.dots ? 0 : 1
            visible: opacity > 0

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.motion.fade
                }
            }

            Glyph {
                anchors.verticalCenter: parent.verticalCenter
                name: "search"
                size: 16
                color: pill.textColor
            }
            Label {
                anchors.verticalCenter: parent.verticalCenter
                textStyle: Theme.type.subheadline
                color: pill.textColor
                text: qsTr("Search")
            }
        }

        TapHandler {
            enabled: !pill.dots
            onTapped: home.searchRequested()
        }

        Row {
            id: pageDots

            anchors.centerIn: parent
            opacity: pill.dots ? 1 : 0
            visible: opacity > 0

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.motion.fade
                }
            }

            Repeater {
                model: pager.pages

                delegate: Item {
                    id: dot

                    required property int index

                    width: 16
                    height: home.pillHeight

                    Rectangle {
                        anchors.centerIn: parent
                        width: 7
                        height: 7
                        radius: 3.5
                        color: pill.onPhoto ? (dot.index === pager.page ? "#ffffff" : "#80ffffff")
                                            : dot.index === pager.page ? Theme.color.label : Theme.color.tertiaryLabel
                    }

                    TapHandler {
                        onTapped: home.goTo(dot.index, true)
                    }
                }
            }
        }
    }

    FolderView {
        id: folderView

        parent: home.folderLayer ?? home
        anchors.fill: parent
        ready: home.folderReady
        iconSize: home.iconSize
        stepX: home.stepX
        stepY: home.stepY
        editing: home.editing
        page: pager.page
        onLaunched: desktopId => home.launched(desktopId)
        onMenuRequested: (desktopId, icon) => home.menuRequested(desktopId, icon)
        onEditingRequested: home.editing = true
        overDock: home.overDock
        // Its window begins under the status bar, and the home screen's at
        // the top of the screen.
        onAppMoved: (desktopId, at) => {
            home.pointer = Qt.point(at.x, at.y + (home.folderLayer ? home.topInset : 0));
            home.folderApp = desktopId;
        }
        onDroppedOnDock: desktopId => home.droppedOnDock(desktopId)
        onDragItemChanged: {
            if (!dragItem)
                home.folderApp = "";
        }
    }

    // A moment on the middle of another icon makes a folder target; a
    // moment on a slot moves the icon there.
    Timer {
        id: hovering

        onTriggered: {
            const cell = home.dragItem;
            if (!cell)
                return;
            if (home.hoverKey !== "") {
                home.folderTarget = home.hoverKey;
            } else if (home.hoverSlot >= 0 && (cell.page !== pager.page || cell.slot !== home.hoverSlot)) {
                HomeLayout.move(cell.key, pager.page, home.hoverSlot);
                home.hoverSlot = -1;
            }
        }
    }

    // Held at the edge: the page beside, and on while it is held there.
    Timer {
        id: edgeWait

        property int direction: 0

        interval: 600
        repeat: true
        onTriggered: {
            home.goTo(pager.page + direction, true);
            if (pager.page === 0 || pager.page === pager.pages - 1)
                stop();
        }
    }

    Timer {
        id: wheelPause

        interval: 250
    }

    Timer {
        id: dotsShown

        interval: 1200
    }

    Timer {
        interval: 600
        running: home.width > 0
        onTriggered: home.animate = true
    }
}
