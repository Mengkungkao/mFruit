// What a sheet with text fields holds: its texts and fields in a column. When
// the on-screen keyboard leaves less room than they need, it scrolls, and the
// field that is typed into comes into view by itself.
//
//     Sheet {
//         detent: form.detentFor(height, 0.5)
//         FieldsForm { id: form; EntryField { ... } }
//     }
import QtQuick
import MFruit

Flickable {
    id: form

    default property alias fields: column.data
    // The field, or the button, that has the keyboard.
    readonly property Item keyboardItem: Window.activeFocusItem

    // The part of a parent this tall that the sheet covers: as usual, or as
    // much as the fields need with the sheet's title bar, up to all of it.
    function detentFor(parentHeight: real, usual: real): real {
        const needed = Theme.space.md + Theme.space.touchTarget + contentHeight;
        return Math.min(1, Math.max(usual, needed / Math.max(1, parentHeight)));
    }

    function reveal() {
        let inside = false;
        for (let item = keyboardItem; item !== null && !inside; item = item.parent)
            inside = item === column;
        if (!inside)
            return;
        const margin = Theme.space.sm;
        const top = keyboardItem.mapToItem(contentItem, 0, 0).y;
        const bottom = top + keyboardItem.height;
        const most = Math.max(0, contentHeight - height);
        if (bottom + margin > contentY + height)
            contentY = Math.min(most, bottom + margin - height);
        // Its top first, were there not room for all of it.
        if (top - margin < contentY)
            contentY = Math.max(0, top - margin);
        contentY = Math.min(contentY, most);
    }

    // Once the change that said so is laid out.
    onKeyboardItemChanged: Qt.callLater(reveal)
    onHeightChanged: Qt.callLater(reveal)
    onContentHeightChanged: Qt.callLater(reveal)

    anchors.fill: parent
    contentHeight: column.height + 2 * Theme.space.lg
    boundsBehavior: Flickable.StopAtBounds
    interactive: contentHeight > height
    clip: true

    Column {
        id: column

        x: Theme.space.margin
        y: Theme.space.lg
        width: form.width - 2 * Theme.space.margin
        spacing: Theme.space.sm
    }
}
