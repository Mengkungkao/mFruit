// The first page of Settings: a large title, a search field, and the pages in
// their groups, each a row with its icon. While something is typed in the
// field, the list gives way to what search finds: pages, and the settings on
// them with their page's name under them.
//
// Keys: typing goes into the field, which has the focus at first; Down and
// Up move through the rows, Enter opens one, and Enter in the field opens
// the first thing found. Escape clears the field.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

StackPage {
    id: page

    required property Catalog catalog
    required property SettingsSearch search
    required property Navigator navigator
    // What a page's row shows on the right, by page: { wifi: "Home" }.
    property var values: ({})
    property alias searchText: field.text
    readonly property alias searchField: field
    readonly property alias flickable: flick
    // The row last opened, to come back to.
    property Item lastRow: null

    // Back on this page: the keyboard where it was.
    function restoreFocus() {
        if (lastRow !== null && lastRow.visible)
            lastRow.forceActiveFocus();
        else
            field.forceActiveFocus();
    }

    function focusSearch() {
        flick.contentY = 0;
        field.forceActiveFocus();
        field.selectAll();
    }

    // Scrolls so that an item of the content shows under the bar.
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
        let next = from.nextItemInFocusChain(forward);
        // The chain wraps round: from the first row Up goes to the field,
        // from the last row Down stays.
        if (next === null || (forward && next === field))
            return;
        next.forceActiveFocus();
    }

    function open(row, pageId, itemId) {
        lastRow = row;
        navigator.open(pageId, itemId);
    }

    NavigationBar {
        id: bar

        width: parent.width
        z: 1
        title: "Settings"
        // The small title once the large one has scrolled under the bar.
        titleShown: flick.contentY > largeTitle.y + largeTitle.height - Theme.space.xs
        lineShown: flick.contentY > 0
    }

    Flickable {
        id: flick

        anchors.fill: parent
        anchors.topMargin: bar.height
        contentWidth: width
        contentHeight: content.height + Theme.space.xxl
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        Column {
            id: content

            width: Math.min(flick.width - 2 * Theme.space.margin, 680)
            x: (flick.width - width) / 2
            spacing: Theme.space.lg

            Label {
                id: largeTitle

                textStyle: Theme.type.largeTitle
                text: "Settings"
                Accessible.role: Accessible.Heading
            }

            SearchField {
                id: field
                objectName: "searchField"

                width: parent.width
                focus: true
                placeholderText: "Search"

                Keys.onDownPressed: page.move(field, true)
                onAccepted: {
                    if (page.search.count > 0) {
                        const first = page.search.get(0);
                        page.open(null, first.page, first.item);
                    }
                }
            }

            // The pages, in their groups.
            Repeater {
                model: page.search.active ? [] : page.catalog.sections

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

            // What search finds.
            GroupedList {
                id: results
                objectName: "results"

                width: content.width
                visible: page.search.active && page.search.count > 0

                Repeater {
                    model: page.search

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
                topPadding: Theme.space.xxxl
                spacing: Theme.space.xs
                visible: page.search.active && page.search.count === 0

                Label {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    textStyle: Theme.type.title3
                    wrapMode: Text.Wrap
                    text: "No Results for \u201c" + page.searchText.trim() + "\u201d"
                }
                Label {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    textStyle: Theme.type.body
                    color: Theme.color.secondaryLabel
                    wrapMode: Text.Wrap
                    text: "Check the spelling, or search for something else."
                }
            }
        }
    }
}
