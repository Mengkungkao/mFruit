// The first page of Settings: who is logged in (AccountHeader), a search field,
// and the pages in their groups, each a row with its icon. It has no title:
// the window's own bar says Settings. While something is typed in the
// field, the list gives way to what search finds: pages, and the settings on
// them with their page's name under them. In a wide window it is the sidebar
// beside the page that is open (compact): the same, without the cards and the
// values.
//
// Keys: typing goes into the field, from anywhere on this page. It does not
// have the focus at first: on a touch screen that would bring up the
// on-screen keyboard. Down and Up move through the rows, Enter opens one, and
// Enter in the field opens the first thing found. Escape clears the field.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import "typing.js" as Typing

StackPage {
    id: page

    required property Catalog catalog
    required property SettingsSearch search
    required property Navigator navigator
    // A sidebar.
    property bool compact: false
    // What a page's row shows on the right, by page: { wifi: "Home" }.
    property var values: ({})
    property alias searchText: field.text
    readonly property alias searchField: field
    readonly property alias flickable: flick
    // The row last opened, to come back to.
    property Item lastRow: null

    // Back on this page: the keyboard where it was, or on the row of pageId,
    // the page that was open.
    function restoreFocus(pageId: string) {
        const row = lastRow !== null && lastRow.visible ? lastRow : rowOf(pageId);
        if (row !== null)
            row.forceActiveFocus();
        else
            flick.forceActiveFocus();
    }

    // The row of a page, or of the one it is inside; or null.
    function rowOf(pageId: string): Item {
        const find = parent => {
            for (const child of parent.children) {
                const found = child.objectName === "page-" + pageId ? child : find(child);
                if (found !== null)
                    return found;
            }
            return null;
        };
        return pageId === "" ? null : find(content) ?? rowOf(catalog.page(pageId).parent ?? "");
    }

    function focusSearch() {
        flick.contentY = 0;
        field.forceActiveFocus();
        field.selectAll();
    }

    // Scrolls so that an item of the content shows.
    function reveal(item) {
        const top = item.mapToItem(content, 0, 0).y;
        const bottom = top + item.height;
        const margin = Theme.space.md;
        if (top - margin < flick.contentY)
            flick.contentY = Math.max(0, top - margin);
        else if (bottom + margin > flick.contentY + flick.height)
            flick.contentY = Math.min(flick.contentHeight - flick.height, bottom + margin - flick.height);
    }

    // Down and Up between the field and the rows.
    function move(from, forward) {
        const next = from.nextItemInFocusChain(forward);
        // The chain goes on into the page beside the list, or wraps round:
        // from the last row Down stays.
        if (next === null || (forward && next === account) || !isMine(next))
            return;
        next.forceActiveFocus();
    }

    function isMine(item): bool {
        for (let above = item; above !== null; above = above.parent) {
            if (above === content)
                return true;
        }
        return false;
    }

    Keys.onPressed: event => {
        if (Typing.search(event, field)) {
            flick.contentY = 0;
            event.accepted = true;
        }
    }

    function open(row, pageId, itemId) {
        lastRow = row;
        navigator.open(pageId, itemId);
    }

    // The sidebar's own background, and the line beside it.
    Rectangle {
        anchors.fill: parent
        visible: page.compact
        color: Theme.color.secondaryGroupedBackground
    }

    // Under the window's bar, once the list goes on under it.
    Rectangle {
        width: parent.width
        height: 1
        z: 1
        visible: flick.contentY > 0
        color: Theme.color.separator
    }

    Flickable {
        id: flick

        anchors.fill: parent
        contentWidth: width
        contentHeight: content.y + content.height + (page.compact ? Theme.space.sm : Theme.space.xxl)
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        // The keyboard at first, until there is a row or the field for it.
        focus: true
        Keys.onDownPressed: page.move(field, true)

        Column {
            id: content

            width: page.compact ? flick.width - 2 * Theme.space.sm : Math.min(flick.width - 2 * Theme.space.margin, 680)
            x: (flick.width - width) / 2
            y: page.compact ? Theme.space.sm : Theme.space.md
            spacing: page.compact ? Theme.space.sm : Theme.space.md

            AccountHeader {
                id: account
                objectName: "account"

                width: parent.width
                compact: page.compact
                current: page.navigator.currentPage === "users"

                Keys.onDownPressed: page.move(account, true)
                Keys.onReturnPressed: page.open(account, "users", "")
                Keys.onEnterPressed: page.open(account, "users", "")
                onActiveFocusChanged: {
                    if (activeFocus)
                        page.reveal(account);
                }
                onClicked: page.open(account, "users", "")
            }

            SearchField {
                id: field
                objectName: "searchField"

                width: parent.width
                placeholderText: "Search"

                Keys.onDownPressed: page.move(field, true)
                Keys.onUpPressed: page.move(field, false)
                onAccepted: {
                    if (page.search.count > 0) {
                        const first = page.search.get(0);
                        page.open(null, first.page, first.item);
                    }
                }
            }

            // The pages, in their groups.
            Repeater {
                model: page.search.active || page.compact ? [] : page.catalog.sections

                GroupedList {
                    id: group

                    required property var modelData

                    width: content.width

                    Repeater {
                        model: group.modelData.pages

                        ListRow {
                            id: row

                            required property var modelData

                            objectName: "page-" + modelData.id
                            text: modelData.title
                            glyph: modelData.glyph
                            glyphColor: Theme.color[modelData.tint]
                            value: page.values[modelData.id] ?? ""
                            accessory: ListRow.Chevron

                            Keys.onDownPressed: page.move(row, true)
                            Keys.onUpPressed: page.move(row, false)
                            Keys.onReturnPressed: page.open(row, modelData.id, "")
                            Keys.onEnterPressed: page.open(row, modelData.id, "")
                            onActiveFocusChanged: {
                                if (activeFocus)
                                    page.reveal(row);
                            }
                            onClicked: page.open(row, modelData.id, "")
                        }
                    }
                }
            }

            // The same in the sidebar.
            Repeater {
                model: page.search.active || !page.compact ? [] : page.catalog.sections

                Column {
                    id: sidebarGroup

                    required property var modelData

                    width: content.width
                    spacing: 2

                    Repeater {
                        model: sidebarGroup.modelData.pages

                        SidebarRow {
                            id: sidebarRow

                            required property var modelData

                            objectName: "page-" + modelData.id
                            width: sidebarGroup.width
                            text: modelData.title
                            glyph: modelData.glyph
                            glyphColor: Theme.color[modelData.tint]
                            current: page.navigator.currentRoot === modelData.id

                            Keys.onDownPressed: page.move(sidebarRow, true)
                            Keys.onUpPressed: page.move(sidebarRow, false)
                            Keys.onReturnPressed: page.open(sidebarRow, modelData.id, "")
                            Keys.onEnterPressed: page.open(sidebarRow, modelData.id, "")
                            onActiveFocusChanged: {
                                if (activeFocus)
                                    page.reveal(sidebarRow);
                            }
                            onClicked: page.open(sidebarRow, modelData.id, "")
                        }
                    }
                }
            }

            // What search finds.
            Column {
                objectName: "sidebarResults"

                width: content.width
                spacing: 2
                visible: page.compact && page.search.active && page.search.count > 0

                Repeater {
                    model: page.compact ? page.search : null

                    SidebarRow {
                        id: sidebarResult

                        required property var model

                        objectName: "result-" + model.page + (model.item !== "" ? "/" + model.item : "")
                        width: content.width
                        text: model.title
                        subtitle: model.subtitle
                        glyph: model.glyph
                        glyphColor: Theme.color[model.tint]
                        current: page.navigator.currentPage === model.page
                                 && page.navigator.currentItem === model.item

                        Keys.onDownPressed: page.move(sidebarResult, true)
                        Keys.onUpPressed: page.move(sidebarResult, false)
                        Keys.onReturnPressed: page.open(sidebarResult, model.page, model.item)
                        Keys.onEnterPressed: page.open(sidebarResult, model.page, model.item)
                        onActiveFocusChanged: {
                            if (activeFocus)
                                page.reveal(sidebarResult);
                        }
                        onClicked: page.open(sidebarResult, model.page, model.item)
                    }
                }
            }
            GroupedList {
                id: results
                objectName: "results"

                width: content.width
                visible: !page.compact && page.search.active && page.search.count > 0

                Repeater {
                    model: page.compact ? null : page.search

                    ListRow {
                        id: result

                        required property var model

                        objectName: "result-" + model.page + (model.item !== "" ? "/" + model.item : "")
                        text: model.title
                        subtitle: model.subtitle
                        glyph: model.glyph
                        glyphColor: Theme.color[model.tint]
                        accessory: ListRow.Chevron

                        Keys.onDownPressed: page.move(result, true)
                        Keys.onUpPressed: page.move(result, false)
                        Keys.onReturnPressed: page.open(result, model.page, model.item)
                        Keys.onEnterPressed: page.open(result, model.page, model.item)
                        onActiveFocusChanged: {
                            if (activeFocus)
                                page.reveal(result);
                        }
                        onClicked: page.open(result, model.page, model.item)
                    }
                }
            }

            // Nothing found.
            Column {
                objectName: "noResults"

                width: content.width
                topPadding: page.compact ? Theme.space.lg : Theme.space.xxxl
                spacing: Theme.space.xs
                visible: page.search.active && page.search.count === 0

                Label {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    textStyle: page.compact ? Theme.type.headline : Theme.type.title3
                    wrapMode: Text.Wrap
                    text: "No Results for \u201c" + page.searchText.trim() + "\u201d"
                }
                Label {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    textStyle: page.compact ? Theme.type.subheadline : Theme.type.body
                    color: Theme.color.secondaryLabel
                    wrapMode: Text.Wrap
                    text: "Check the spelling, or search for something else."
                }
            }
        }
    }
}
