// A list of apps in mFruit Store, in as many columns as there is room for: all
// of them, those of a category or those that are installed, as AppList.filter
// says; while something is typed, what search finds. Without a list it says
// why, with Try Again.
//
// Keys: typing goes into the search field, which has the focus at first; Down
// goes to the list, where the arrows move and Enter opens; Enter in the field
// opens the first app found. Escape clears the field.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import MFruit

StackPage {
    id: page

    required property Store store
    property string title: "All Apps"
    // Where its back button goes, or "" for none.
    property string backText: ""
    property int columns: 1
    property real margin: Theme.space.margin
    // Where the search field is; null for this page's own top.
    property Item searchHost: null
    readonly property AppList apps: store.apps
    property alias searchText: field.text
    readonly property alias searchField: field
    readonly property alias list: list
    readonly property real contentWidth: width - 2 * margin

    signal opened(string appId)
    signal backClicked()
    // Something was typed.
    signal searched()

    // Back on this page: the keyboard where it was.
    function restoreFocus() {
        if (field.activeFocus)
            return;
        if (list.currentIndex >= 0 && list.count > 0)
            list.forceActiveFocus();
        else
            field.forceActiveFocus();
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
        Label {
            id: largeTitle
            objectName: "listTitle"

            x: page.margin
            y: backButton.shown ? backButton.y + backButton.height : Theme.space.md
            width: page.contentWidth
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
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: Theme.color.separator
            visible: list.contentY > list.originY
        }
    }

    SearchField {
        id: field
        objectName: "searchField"

        width: parent !== null ? parent.width : 0
        focus: true
        placeholderText: "Search Apps"
        onTextEdited: page.searched()
        Keys.onDownPressed: {
            if (list.count === 0 || !page.visible)
                return;
            list.currentIndex = Math.max(0, list.currentIndex);
            list.forceActiveFocus();
        }
        onAccepted: {
            if (page.apps.searching)
                page.open(0);
        }
    }

    GridView {
        id: list
        objectName: "appList"

        x: page.margin - Theme.space.xs
        y: top.height
        width: page.contentWidth + 2 * Theme.space.xs
        height: parent.height - y
        model: page.apps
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

        Keys.onUpPressed: {
            if (currentIndex >= page.columns) {
                moveCurrentIndexUp();
            } else {
                page.reset();
                field.forceActiveFocus();
            }
        }
        Keys.onReturnPressed: page.open(currentIndex)
        Keys.onEnterPressed: page.open(currentIndex)

        delegate: Item {
            id: item

            required property int index
            required property string appId
            required property string name
            required property string summary
            required property url icon
            required property bool installed
            required property string origin

            width: list.cellWidth
            height: list.cellHeight

            AppRow {
                objectName: "app-" + item.appId

                x: Theme.space.xxs
                width: parent.width - 2 * x
                height: parent.height
                text: item.name
                summary: item.summary
                iconSource: item.icon
                note: item.installed && page.apps.filter !== "installed" ? "Installed"
                      : item.origin === "pi-apps" ? "Pi-Apps" : ""
                current: item.GridView.isCurrentItem && list.activeFocus
                onClicked: {
                    list.currentIndex = item.index;
                    page.open(item.index);
                }
            }
        }
    }

    // Instead of the list.
    Column {
        objectName: "message"

        readonly property bool nothingFound: page.apps.total > 0 && page.apps.count === 0

        x: (parent.width - width) / 2
        y: top.height + Theme.space.xxxl
        width: Math.min(page.contentWidth, 480)
        spacing: Theme.space.sm
        visible: page.store.loading || page.store.problem !== "" || nothingFound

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
