// The places to go to in mFruit Store's window: a sidebar with room for the
// search field in a wide window, a rail of icons in a medium one, and tabs
// along the bottom in a narrow one.
//
// Keys: Tab goes from one to the next, Enter or Space goes there.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Item {
    id: navigation

    // "wide", "medium" or "narrow": see StoreView.
    required property string layout
    // { id, title, glyph } of each, and the ID of the one shown.
    required property var places
    required property string current
    // Numbers to show on them, by ID.
    property var badges: ({})
    // Where the search field goes in a wide window.
    readonly property alias searchSlot: searchSlot

    signal chosen(string id)

    implicitWidth: layout === "wide" ? 240 : 88
    implicitHeight: 64

    Rectangle {
        anchors.fill: parent
        color: Theme.color.secondaryGroupedBackground
    }
    // Between it and the page.
    Rectangle {
        x: navigation.layout === "narrow" ? 0 : parent.width - 1
        width: navigation.layout === "narrow" ? parent.width : 1
        height: navigation.layout === "narrow" ? 1 : parent.height
        color: Theme.color.separator
    }

    Item {
        id: searchSlot

        x: Theme.space.sm
        y: Theme.space.md
        width: parent.width - 2 * Theme.space.sm
        height: 36
    }

    Repeater {
        model: navigation.places

        NavButton {
            required property var modelData
            required property int index
            readonly property real tabWidth: (navigation.width - 2 * Theme.space.xs) / navigation.places.length

            objectName: "nav-" + modelData.id
            layout: navigation.layout
            glyph: modelData.glyph
            text: modelData.title
            badge: navigation.badges[modelData.id] ?? 0
            current: modelData.id === navigation.current
            x: layout === "narrow" ? Theme.space.xs + index * tabWidth : layout === "wide" ? Theme.space.sm
                                                                                          : Theme.space.xs
            y: layout === "narrow" ? Theme.space.xxs
               : layout === "wide" ? searchSlot.y + searchSlot.height + Theme.space.md + index * (height + Theme.space.xxs)
                                   : Theme.space.md + index * (height + Theme.space.xs)
            width: layout === "narrow" ? tabWidth : navigation.width - 2 * x
            onClicked: navigation.chosen(modelData.id)
        }
    }
}
