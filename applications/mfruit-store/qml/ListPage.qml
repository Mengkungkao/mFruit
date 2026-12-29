// The first page of mFruit Store: a search field, and the apps, those installed
// first; while something is typed, what search finds. Without a list it says
// why, with Try Again.
//
// Keys: typing goes into the field, which has the focus at first; Down goes
// to the list, where Down and Up move and Enter opens; Enter in the field
// opens the first app found. Escape clears the field.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

StackPage {
    id: page

    required property Store store
    readonly property AppList apps: store.apps
    property alias searchText: field.text
    readonly property alias searchField: field
    readonly property alias list: list
    readonly property real contentWidth: Math.min(width - 2 * Theme.space.margin, 680)

    signal opened(string appId)

    // Back on this page: the keyboard where it was.
    function restoreFocus() {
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

    function open(row) {
        const id = apps.idAt(row);
        if (id !== "")
            opened(id);
    }

    Binding {
        target: page.apps
        property: "query"
        value: field.text
    }

    // A new search starts at its top.
    Connections {
        target: page.apps

        function onQueryChanged() {
            list.currentIndex = -1;
            list.positionViewAtBeginning();
        }
    }

    Item {
        id: top

        width: parent.width
        height: field.y + field.height + Theme.space.md
        z: 1

        Rectangle {
            anchors.fill: parent
            color: Theme.color.groupedBackground
        }
        Label {
            id: largeTitle

            x: (parent.width - page.contentWidth) / 2
            y: Theme.space.md
            textStyle: Theme.type.largeTitle
            text: "mFruit Store"
            Accessible.role: Accessible.Heading
        }
        SearchField {
            id: field
            objectName: "searchField"

            x: largeTitle.x
            y: largeTitle.y + largeTitle.height + Theme.space.sm
            width: page.contentWidth
            focus: true
            Keys.onDownPressed: {
                if (list.count === 0)
                    return;
                list.currentIndex = Math.max(0, list.currentIndex);
                list.forceActiveFocus();
            }
            onAccepted: {
                if (page.apps.searching)
                    page.open(0);
            }
        }
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: Theme.color.separator
            visible: list.contentY > list.originY
        }
    }

    ListView {
        id: list
        objectName: "appList"

        anchors.fill: parent
        anchors.topMargin: top.height
        model: page.apps
        currentIndex: -1
        // The focus ring moves with the keyboard, at once.
        highlightFollowsCurrentItem: true
        highlightMoveDuration: 0
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        bottomMargin: Theme.space.xxl

        Keys.onUpPressed: {
            if (currentIndex > 0) {
                decrementCurrentIndex();
            } else {
                currentIndex = -1;
                positionViewAtBeginning();
                field.forceActiveFocus();
            }
        }
        Keys.onReturnPressed: page.open(currentIndex)
        Keys.onEnterPressed: page.open(currentIndex)

        section.property: "section"
        section.delegate: Item {
            id: heading

            required property string section

            width: list.width
            height: section === "" ? 0 : label.height + Theme.space.xs + (y > list.originY ? Theme.space.lg : 0)
            visible: section !== ""

            Label {
                id: label

                x: (parent.width - page.contentWidth) / 2 + Theme.space.md
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Theme.space.xs
                textStyle: Theme.type.footnote
                color: Theme.color.secondaryLabel
                text: heading.section
                Accessible.role: Accessible.Heading
            }
        }

        delegate: Item {
            id: item

            required property int index
            required property string appId
            required property string name
            required property string summary
            required property url icon
            required property bool installed
            required property string origin

            width: list.width
            height: row.implicitHeight

            AppRow {
                id: row
                objectName: "app-" + item.appId

                x: (parent.width - page.contentWidth) / 2
                width: page.contentWidth
                text: item.name
                summary: item.summary
                iconSource: item.icon
                note: page.apps.searching && item.installed ? "Installed" : item.origin === "pi-apps" ? "Pi-Apps" : ""
                first: item.index === 0 || item.ListView.previousSection !== item.ListView.section
                last: item.index === list.count - 1 || item.ListView.nextSection !== item.ListView.section
                current: item.ListView.isCurrentItem && list.activeFocus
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
        width: page.contentWidth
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
                  : "No Results for \u201C" + field.text.trim() + "\u201D"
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
                                          : "Check the spelling, or search for something else."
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
