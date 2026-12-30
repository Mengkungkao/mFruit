// General: the pages inside it, each a row with its icon and, where there is
// something to say, a value: updates that wait, the space in use. They open
// over this page, with the way back to it (Navigator).
//
// Keys: Down and Up move through the rows, Enter opens one.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

DetailPage {
    id: page

    required property Navigator navigator
    // What a row shows on the right, by page: { "software-update": "2 Updates" }.
    property var values: ({})
    // The page one came back from, when this one was not under it: its row
    // has the keyboard.
    property string from: ""

    // The next row, or the one before; past the ends it stays.
    function move(row: Item, forward: bool) {
        const next = row.nextItemInFocusChain(forward);
        if (isSetting(next))
            next.forceActiveFocus();
    }

    GroupedList {
        width: parent.width

        Repeater {
            model: page.catalog.pagesIn(page.pageId)

            ListRow {
                id: row

                required property var modelData
                required property int index

                objectName: "page-" + modelData.id
                focus: page.from === "" ? index === 0 : page.from === modelData.id
                text: modelData.title
                glyph: modelData.glyph
                glyphColor: Theme.color[modelData.tint]
                value: page.values[modelData.id] ?? ""
                accessory: ListRow.Chevron

                Keys.onDownPressed: page.move(row, true)
                Keys.onUpPressed: page.move(row, false)
                Keys.onReturnPressed: click()
                Keys.onEnterPressed: click()
                onClicked: {
                    // Back here, the keyboard is on this row.
                    row.forceActiveFocus();
                    page.navigator.open(modelData.id);
                }
            }
        }
    }
}
