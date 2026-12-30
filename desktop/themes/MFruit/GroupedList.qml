// A group of ListRows on a rounded card, with an optional line above it and
// a note below, as in a settings screen:
//
//     GroupedList {
//         width: parent.width
//         header: "Connections"
//         footer: "Bluetooth is off while Airplane Mode is on."
//         ListRow { text: "Wi-Fi"; glyph: "wifi"; glyphColor: Theme.color.blue; value: "Home"; accessory: ListRow.Chevron }
//         ListRow { text: "Bluetooth"; glyph: "bluetooth"; glyphColor: Theme.color.blue; accessory: ListRow.Toggle }
//     }
//
// The rows stack on the card, as wide as it; each draws the line under it,
// except the last. Put it on Theme.color.groupedBackground.
import QtQuick

Column {
    id: root

    property string header: ""
    property string footer: ""
    // The rows. Anything can go on the card; ListRow is made for it.
    default property alias rows: rowColumn.data

    spacing: Theme.space.xs

    Label {
        width: root.width
        visible: root.header !== ""
        leftPadding: Theme.space.md
        rightPadding: Theme.space.md
        textStyle: Theme.type.footnote
        color: Theme.color.secondaryLabel
        elide: Text.ElideRight
        text: root.header
    }

    Rectangle {
        width: root.width
        height: rowColumn.height
        radius: Theme.radius.card
        color: Theme.color.secondaryGroupedBackground

        // Over the rows, whose highlight would hide it.
        Rectangle {
            objectName: "edge"
            anchors.fill: parent
            z: 1
            radius: parent.radius
            color: "transparent"
            border.width: 1
            border.color: Theme.color.separator
            visible: Theme.highContrast
        }

        Column {
            id: rowColumn

            // Every row as wide as the card.
            function fit() {
                for (const child of children)
                    child.width = Qt.binding(() => rowColumn.width);
            }

            width: parent.width
            onChildrenChanged: fit()
        }
    }

    Label {
        width: root.width
        visible: root.footer !== ""
        leftPadding: Theme.space.md
        rightPadding: Theme.space.md
        textStyle: Theme.type.footnote
        color: Theme.color.secondaryLabel
        wrapMode: Text.WordWrap
        text: root.footer
    }
}
