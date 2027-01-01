// The menu of an app in the dock, as on a Mac: a small frosted card over its
// icon (under it where there is no room, as on the home screen), with
// - its windows by name, when it has several;
// - Open, or Show, or Minimise and Full Screen;
// - Add to Dock or Remove from Dock;
// - Quit, which closes its windows, so that the app can ask about what is
//   not saved; and last, in red, Terminate, which ends it at once. That
//   asks once more in the same place, and a double click is not two presses.
// It shows the app it is given (DockApps.describe) and says what was chosen;
// DockMenu.qml does it. The arrow keys, Return and Space choose, Escape or a
// click beside the card dismisses it.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Item {
    id: panel

    // As DockApps.describe() has it; empty once the app has gone.
    property var app: ({})
    property bool canTerminate: false
    // The icon, in this item's coordinates.
    property rect anchor: Qt.rect(0, 0, 0, 0)
    // The status bar, which the card keeps clear of.
    property int topInset: 0
    // Opened with a finger: taller rows.
    property bool touch: false
    property Item backdrop: null
    // Terminate has been pressed once.
    property bool confirming: false
    property int confirmDelay: 500
    readonly property string question: qsTr("Terminate? Unsaved work is lost")
    // The row that the pointer or the keys are on: -1 for none.
    property int current: -1
    readonly property alias card: card

    signal chosen(string action, int window)
    signal dismissed

    readonly property var entries: {
        const windows = app.windows;
        if (!windows)
            return [];
        const line = { action: "line", text: "", window: 0 };
        const list = [];
        const add = (action, text, window) => list.push({ action: action, text: text, window: window ?? 0 });
        if (windows.length > 1) {
            for (const one of windows)
                add("window", one.title !== "" ? one.title : app.name, one.id);
            list.push(line);
        }
        if (windows.length === 0) {
            add("open", qsTr("Open"));
        } else if (windows.every(one => one.minimized)) {
            add("open", qsTr("Show"));
        } else {
            add("minimize", qsTr("Minimise"));
            if (windows.some(one => one.maximized))
                add("window again", qsTr("Leave Full Screen"));
            else
                add("fullScreen", qsTr("Full Screen"));
        }
        if (app.desktopId !== "") {
            list.push(line);
            if (app.pinned)
                add("unpin", qsTr("Remove from Dock"));
            else
                add("pin", qsTr("Add to Dock"));
        }
        if (windows.length > 0 || canTerminate)
            list.push(line);
        if (windows.length > 0)
            add("quit", qsTr("Quit"));
        if (canTerminate)
            add("terminate", qsTr("Terminate"));
        return list;
    }

    // As it opens: nothing chosen yet, and the keys come here.
    function begin() {
        confirming = false;
        current = -1;
        forceActiveFocus();
    }

    function choose(index: int) {
        const entry = entries[index];
        if (!entry || entry.action === "line")
            return;
        if (entry.action === "terminate") {
            if (!confirming) {
                confirming = true;
                confirmWait.restart();
                return;
            }
            if (confirmWait.running)
                return;
        }
        chosen(entry.action, entry.window);
    }

    function step(by: int) {
        const count = entries.length;
        let next = current < 0 ? (by > 0 ? 0 : count - 1) : (current + by + count) % count;
        while (count > 0 && entries[next].action === "line")
            next = (next + by + count) % count;
        current = next;
        const row = rows.itemAt(next);
        if (row)
            scroller.contentY = Math.max(0, row.y + row.height - scroller.height, Math.min(scroller.contentY, row.y));
    }

    onAppChanged: {
        if (!app.windows)
            dismissed();
    }
    // On to another row: it is asked from the start again.
    onCurrentChanged: {
        if (confirming && current >= 0 && entries[current]?.action !== "terminate")
            confirming = false;
    }

    Keys.onDownPressed: step(1)
    Keys.onUpPressed: step(-1)
    Keys.onReturnPressed: choose(current)
    Keys.onEnterPressed: choose(current)
    Keys.onSpacePressed: choose(current)
    Keys.onEscapePressed: dismissed()

    Timer {
        id: confirmWait

        interval: panel.confirmDelay
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: panel.dismissed()
    }

    MaterialRect {
        id: card

        readonly property int wanted: column.implicitHeight + 2 * Theme.space.xs
        readonly property int roomAbove: panel.anchor.y - Theme.space.xs - panel.topInset - 4
        readonly property int roomBelow: panel.height - panel.anchor.y - panel.anchor.height - 2 * Theme.space.xs
        readonly property bool above: wanted <= roomAbove || roomAbove >= roomBelow

        readonly property int margins: 2 * (Theme.space.sm + Theme.space.xs) + 4

        // As wide as its longest line, up to 320; but the question Terminate
        // asks always fits, from the start, so that the card does not change
        // under the pointer.
        width: Math.min(panel.width - 16, Math.max(200, Math.min(320, Math.ceil(widest.width) + margins),
                                                   panel.canTerminate ? Math.ceil(asked.width) + margins : 0))
        height: Math.min(wanted, above ? roomAbove : roomBelow)
        x: Math.round(Math.max(8, Math.min(panel.width - 8 - width, panel.anchor.x + panel.anchor.width / 2 - width / 2)))
        y: above ? panel.anchor.y - Theme.space.xs - height : panel.anchor.y + panel.anchor.height + Theme.space.xs
        radius: Theme.radius.panel
        material: Theme.material.thick
        backdrop: panel.backdrop
        backdropOffset: Qt.point(x, y)

        Accessible.role: Accessible.PopupMenu
        Accessible.name: panel.app.name ?? ""

        // A click between the rows stays with the card.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton | Qt.RightButton
        }

        TextMetrics {
            id: widest

            font: Theme.type.subheadline.font
            text: panel.entries.map(one => one.text).reduce((a, b) => b.length > a.length ? b : a, "")
        }
        TextMetrics {
            id: asked

            font: Theme.type.subheadline.font
            text: panel.question
        }

        Flickable {
            id: scroller

            anchors.fill: parent
            anchors.margins: Theme.space.xs
            contentHeight: column.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height
            clip: interactive

            Column {
                id: column

                width: scroller.width

                Repeater {
                    id: rows

                    model: panel.entries

                    delegate: Item {
                        id: row

                        required property var modelData
                        required property int index
                        readonly property bool line: modelData.action === "line"
                        readonly property bool marked: panel.current === index
                        readonly property bool red: modelData.action === "terminate"
                        // The list stays as it is while Terminate asks: rows
                        // made anew would move under the pointer.
                        readonly property string text: red && panel.confirming ? panel.question : modelData.text

                        objectName: line ? "" : "menuRow " + modelData.action
                                                + (modelData.action === "window" ? " " + index : "")
                        width: column.width
                        height: line ? 9 : Math.max(panel.touch ? 44 : 30, label.implicitHeight + 8)

                        Accessible.role: line ? Accessible.Separator : Accessible.MenuItem
                        Accessible.name: text
                        Accessible.onPressAction: panel.choose(index)

                        Rectangle {
                            visible: row.line
                            anchors.centerIn: parent
                            width: parent.width - 2 * Theme.space.sm
                            height: 1
                            color: Theme.color.separator
                        }
                        Rectangle {
                            visible: !row.line && row.marked
                            anchors.fill: parent
                            radius: Theme.radius.control
                            color: row.red ? Theme.color.danger : Theme.color.accent
                        }
                        Label {
                            id: label

                            objectName: "label"
                            visible: !row.line
                            anchors.verticalCenter: parent.verticalCenter
                            x: Theme.space.sm
                            width: parent.width - 2 * Theme.space.sm
                            textStyle: Theme.type.subheadline
                            elide: Text.ElideRight
                            color: row.marked ? (row.red ? (Theme.dark ? "#000000" : "#ffffff") : Theme.color.accentLabel)
                                 : row.red ? Theme.color.danger : Theme.color.label
                            text: row.text
                        }
                        MouseArea {
                            anchors.fill: parent
                            enabled: !row.line
                            hoverEnabled: true
                            onPositionChanged: panel.current = row.index
                            onEntered: panel.current = row.index
                            onClicked: panel.choose(row.index)
                        }
                    }
                }
            }
        }
    }
}
