// A list of apps in mFruit Store, in as many columns as there is room for: all
// of them, those of a category or those that are installed, as AppList.filter
// says; while something is typed, what search finds. Without a list it says
// why, with Try Again.
//
// Keys: typing goes into the search field, from anywhere on this page. It does
// not have the focus at first: on a touch screen that would bring up the
// on-screen keyboard. Down goes to the list, where the arrows move and Enter
// opens; Enter in the field opens the first app found. Escape clears the field.
// Space presses the button of the app that the keyboard is on.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import MFruit
import "typing.js" as Typing

StackPage {
    id: page

    required property Store store
    property string title: "All Apps"
    // mFruit Store's own icon goes before the title.
    property bool showsLogo: false
    // Where its back button goes, or "" for none.
    property string backText: ""
    property int columns: 1
    property real margin: Theme.space.margin
    // Where the search field is; null for this page's own top.
    property Item searchHost: null
    // Above and below the rows, scrolling with them; null for none. A page
    // with a header says itself what there is.
    property Component header: null
    property Component footer: null
    // Instead of the list, under the title and the search field, what is put in
    // bodySlot; bodyScrolled says that it is not at its top.
    property bool showsList: true
    property bool bodyScrolled: false
    readonly property alias bodySlot: bodySlot
    readonly property AppList apps: store.apps
    property alias searchText: field.text
    readonly property alias searchField: field
    readonly property alias list: list
    readonly property alias rest: rest
    readonly property real contentWidth: width - 2 * margin

    signal opened(string appId)
    // Get or Update, for an app that needs no page for it.
    signal got(string appId)
    signal cancelled(string appId)
    signal launched(string appId)
    signal backClicked()
    // The keyboard is to go to what is in bodySlot.
    signal bodyEntered()
    // Something was typed.
    signal searched()

    // From the header to the first row.
    function enterList() {
        if (list.count === 0)
            return;
        list.currentIndex = Math.max(0, list.currentIndex);
        list.forceActiveFocus();
    }

    // To the button above the rows, when there is one to press.
    function enterHeader() {
        const updates = list.headerItem as UpdatesHeader;
        return updates !== null && updates.takeKeyboard();
    }

    // The keyboard went to something above or below the rows: it is seen.
    readonly property Item keyboardItem: Window.activeFocusItem
    onKeyboardItemChanged: {
        let item = keyboardItem;
        while (item !== null && item !== list.headerItem && item !== list.footerItem)
            item = item.parent;
        if (item === null)
            return;
        const top = keyboardItem.mapToItem(list, 0, 0).y - Theme.space.md;
        const bottom = top + keyboardItem.height + 2 * Theme.space.md;
        const end = list.originY + list.contentHeight + list.bottomMargin - list.height;
        if (top < 0)
            list.contentY = Math.max(list.originY, list.contentY + top);
        else if (bottom > list.height)
            list.contentY = Math.max(list.originY, Math.min(end, list.contentY + bottom - list.height));
    }

    // Back on this page: the keyboard where it was.
    function restoreFocus() {
        if (field.activeFocus)
            return;
        if (list.currentIndex >= 0 && list.count > 0)
            list.forceActiveFocus();
        else
            rest.forceActiveFocus();
    }

    // Down from the search field, or from nowhere yet.
    function goDown() {
        if (!visible)
            return;
        if (!showsList)
            bodyEntered();
        else if (!enterHeader())
            enterList();
    }

    function openFirst() {
        if (apps.searching)
            open(0);
    }

    Keys.onPressed: event => {
        if (Typing.search(event, field))
            event.accepted = true;
    }

    function focusSearch() {
        list.currentIndex = -1;
        field.forceActiveFocus();
        field.selectAll();
    }

    // From its top.
    function reset() {
        list.currentIndex = -1;
        list.positionViewAtBeginning();
    }

    function open(row) {
        const id = apps.idAt(row);
        if (id !== "")
            opened(id);
    }

    // The field keeps what is typed, and the keyboard, when it moves.
    function placeField() {
        const focused = field.focus && above === null;
        field.parent = searchHost !== null ? searchHost : ownSlot;
        if (focused)
            field.forceActiveFocus();
    }

    onSearchHostChanged: placeField()
    Component.onCompleted: placeField()

    Binding {
        target: page.apps
        property: "query"
        value: field.text
    }

    // Another list starts at its top.
    Connections {
        target: page.apps

        function onQueryChanged() {
            page.reset();
        }
        function onFilterChanged() {
            page.reset();
        }
    }

    Item {
        id: top

        width: parent.width
        height: ownSlot.y + ownSlot.height + Theme.space.sm
        z: 1

        Rectangle {
            anchors.fill: parent
            color: Theme.color.groupedBackground
        }
        T.AbstractButton {
            id: backButton
            objectName: "listBack"

            x: page.margin - Theme.space.xs
            y: Theme.space.xs
            readonly property bool shown: page.backText !== "" && !page.apps.searching

            visible: shown
            width: implicitContentWidth + leftPadding + rightPadding
            height: 36
            leftPadding: 0
            rightPadding: Theme.space.xs
            focusPolicy: Qt.TabFocus
            text: page.backText
            onClicked: page.backClicked()
            Keys.onReturnPressed: click()
            Keys.onEnterPressed: click()

            Accessible.role: Accessible.Button
            Accessible.name: "Back to " + text

            contentItem: Row {
                spacing: Theme.space.xxs
                opacity: backButton.down ? 0.4 : 1

                Glyph {
                    anchors.verticalCenter: parent.verticalCenter
                    name: "chevronLeft"
                    size: 22
                    weight: 2.6
                    color: Theme.color.accent
                }
                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    textStyle: Theme.type.body
                    emphasized: backButton.visualFocus
                    color: Theme.color.accent
                    text: backButton.text
                }
            }
        }
        AppIcon {
            id: logo
            objectName: "listLogo"

            x: page.margin
            y: largeTitle.y + (largeTitle.height - height) / 2
            visible: page.showsLogo && !page.apps.searching
            size: 36
            source: Qt.resolvedUrl("org.mfruitos.Store.svg")
            // The title says it.
            enabled: false
            Accessible.ignored: true
        }
        Label {
            id: largeTitle
            objectName: "listTitle"

            x: logo.visible ? logo.x + logo.width + Theme.space.sm : page.margin
            y: backButton.shown ? backButton.y + backButton.height : Theme.space.md
            width: page.margin + page.contentWidth - x
            textStyle: Theme.type.largeTitle
            elide: Text.ElideRight
            text: page.apps.searching ? "Search" : page.title
            Accessible.role: Accessible.Heading
        }
        Item {
            id: ownSlot

            x: page.margin
            y: largeTitle.y + largeTitle.height + (height > 0 ? Theme.space.sm : 0)
            width: page.contentWidth
            height: page.searchHost === null ? 36 : 0
        }
        Rectangle {
            objectName: "separator"

            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: Theme.color.separator
            visible: page.showsList ? list.contentY > list.originY : page.bodyScrolled
        }
    }

    // Has the keyboard until there is a row or the field for it.
    Item {
        id: rest

        focus: true
        Keys.onDownPressed: page.goDown()
        Keys.onReturnPressed: page.openFirst()
        Keys.onEnterPressed: page.openFirst()
        Keys.onEscapePressed: event => {
            event.accepted = field.text !== "";
            field.clear();
        }
    }

    SearchField {
        id: field
        objectName: "searchField"

        width: parent !== null ? parent.width : 0
        placeholderText: "Search Apps"
        onTextEdited: page.searched()
        Keys.onDownPressed: page.goDown()
        onAccepted: page.openFirst()
    }

    GridView {
        id: list
        objectName: "appList"

        x: page.margin - Theme.space.xs
        y: top.height
        width: page.contentWidth + 2 * Theme.space.xs
        height: parent.height - y
        visible: page.showsList
        // Nothing is made that is not seen.
        model: page.showsList ? page.apps : null
        currentIndex: -1
        cellWidth: Math.floor(width / page.columns)
        cellHeight: 80
        // Items that leave the screen come back with other apps, and some are
        // ready before they are seen.
        reuseItems: true
        cacheBuffer: 480
        // The focus ring moves with the keyboard, at once.
        highlightMoveDuration: 0
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        bottomMargin: Theme.space.xl
        header: page.header
        footer: page.footer

        // A header that grows does so upwards: at the top, that is followed.
        property bool atTop: true
        onContentYChanged: atTop = contentY <= originY + 1
        onOriginYChanged: {
            if (atTop)
                Qt.callLater(stayAtTop);
        }
        // Scrolling moves the origin too, before contentY says so.
        function stayAtTop() {
            if (atTop)
                positionViewAtBeginning();
        }

        Keys.onUpPressed: {
            if (currentIndex >= page.columns) {
                moveCurrentIndexUp();
            } else {
                page.reset();
                if (!page.enterHeader())
                    field.forceActiveFocus();
            }
        }
        Keys.onReturnPressed: page.open(currentIndex)
        Keys.onEnterPressed: page.open(currentIndex)
        Keys.onSpacePressed: {
            const item = currentItem as AppCell;
            if (item !== null)
                item.act();
        }

        delegate: AppCell {
            width: list.cellWidth
            height: list.cellHeight
            current: GridView.isCurrentItem && list.activeFocus
            onClicked: {
                list.currentIndex = index;
                page.open(index);
            }
            onOpened: page.opened(appId)
            onGot: page.got(appId)
            onCancelled: page.cancelled(appId)
            onLaunched: page.launched(appId)
        }
    }

    Item {
        id: bodySlot

        x: list.x
        y: list.y
        width: list.width
        height: list.height
        visible: !page.showsList
    }

    // Instead of the list.
    Column {
        objectName: "message"

        readonly property bool nothingFound: page.apps.total > 0 && page.apps.count === 0 && page.header === null

        x: (parent.width - width) / 2
        y: top.height + Theme.space.xxxl
        width: Math.min(page.contentWidth, 480)
        spacing: Theme.space.sm
        visible: nothingFound || (page.header === null && (page.store.loading || page.store.problem !== ""))

        ActivityIndicator {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: page.store.loading
        }
        Label {
            objectName: "messageTitle"

            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            textStyle: Theme.type.title3
            wrapMode: Text.Wrap
            text: page.store.loading ? (page.store.waiting ? "Waiting for another update to finish"
                                                           : "Getting the List of Apps\u2026")
                  : page.store.problem !== "" ? "No Apps to Show"
                  : page.apps.searching ? "No Results for \u201C" + field.text.trim() + "\u201D"
                  : "No Apps Here Yet"
        }
        Label {
            objectName: "messageText"

            width: parent.width
            visible: text !== ""
            horizontalAlignment: Text.AlignHCenter
            textStyle: Theme.type.body
            color: Theme.color.secondaryLabel
            wrapMode: Text.Wrap
            text: page.store.loading ? "" : page.store.problem !== "" ? page.store.problem
                  : page.apps.searching ? "Check the spelling, or search for something else."
                  : "Apps that you install are shown here."
        }
        PillButton {
            objectName: "tryAgain"

            anchors.horizontalCenter: parent.horizontalCenter
            visible: page.store.problem !== ""
            text: "Try Again"
            onClicked: page.store.reload()
        }
    }
}
