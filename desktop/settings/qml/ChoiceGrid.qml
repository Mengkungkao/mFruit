// Choices beside each other on a GroupedList's card, of which one is in use:
//
//     ChoiceGrid {
//         id: grid
//         tileWidth: 184
//         model: look.wallpapers
//         delegate: ChoiceTile { required property var model; width: grid.cellWidth; checked: model.current }
//     }
//
// As many go in a row as fit. The keyboard's Tab stops here once, at the one
// in use; the arrow keys go along the others, and Space or Enter chooses.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

FocusScope {
    id: root

    property alias model: repeater.model
    property alias delegate: repeater.delegate
    // How wide a tile is, and how many go in a row at least: in a narrow
    // window they are made smaller for that.
    property real tileWidth: 100
    property int leastColumns: 1
    // All of them in one row, or else leastColumns in each: never one that is
    // left over in a row of its own.
    property bool evenRows: false
    property alias spacing: grid.columnSpacing
    property alias rowSpacing: grid.rowSpacing
    readonly property real available: width - 2 * Theme.space.lg
    readonly property int fitting: Math.floor((available + spacing) / (tileWidth + spacing))
    readonly property int columns: Math.max(1, leastColumns,
                                            evenRows && fitting < repeater.count ? 1 : Math.min(repeater.count, fitting))
    readonly property real cellWidth: Math.max(1, Math.min(tileWidth,
                                                           (available - (columns - 1) * spacing) / columns))
    // Where it is in its column, for the line under it.
    readonly property bool last: Positioner.isLastItem

    // The keyboard's place while it is elsewhere, wherever the arrow keys had
    // gone: Tab comes in at the one in use. And when the tile it was on has
    // been replaced.
    function rest() {
        let at = 0;
        for (let i = 0; i < repeater.count; ++i) {
            const tile = repeater.itemAt(i) as ChoiceTile;
            if (tile?.activeFocus)
                return;
            if (tile?.checked)
                at = i;
        }
        const tile = repeater.itemAt(at);
        if (tile !== null)
            tile.focus = true;
    }

    function step(by) {
        for (let i = 0; i < repeater.count; ++i) {
            if (!repeater.itemAt(i).activeFocus)
                continue;
            if (i + by >= 0 && i + by < repeater.count)
                repeater.itemAt(i + by).forceActiveFocus(Qt.TabFocusReason);
            return;
        }
    }

    implicitWidth: 320
    implicitHeight: grid.height + 2 * Theme.space.lg
    activeFocusOnTab: true
    onActiveFocusChanged: rest()

    Keys.onPressed: event => {
        const steps = { [Qt.Key_Left]: -1, [Qt.Key_Right]: 1, [Qt.Key_Up]: -columns, [Qt.Key_Down]: columns };
        // Alt+Left goes back, as everywhere.
        if (steps[event.key] === undefined || (event.modifiers & Qt.AltModifier))
            return;
        event.accepted = true;
        step(steps[event.key]);
    }

    Grid {
        id: grid

        anchors.centerIn: parent
        columns: root.columns
        columnSpacing: Theme.space.lg
        rowSpacing: Theme.space.md

        Repeater {
            id: repeater

            onItemAdded: (index, item) => {
                const tile = item as ChoiceTile;
                tile.checkedChanged.connect(root.rest);
                // The mouse takes the keyboard along, when it is here.
                tile.clicked.connect(() => {
                    if (root.activeFocus)
                        tile.forceActiveFocus(Qt.MouseFocusReason);
                });
                // Once they are all there.
                Qt.callLater(root.rest);
            }
            onItemRemoved: Qt.callLater(root.rest)
        }
    }

    Rectangle {
        x: Theme.space.md
        y: root.height - height
        width: root.width - x
        height: 1
        visible: !root.last
        color: Theme.color.separator
    }
}
