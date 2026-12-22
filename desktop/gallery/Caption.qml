// A component in the Gallery with a short line under it saying which state
// or variant it shows.
import QtQuick
import MFruit

Column {
    id: root

    property alias text: caption.text
    // The component shown.
    default property alias content: holder.data

    spacing: Theme.space.xs

    Item {
        id: holder

        width: childrenRect.width
        height: childrenRect.height
    }
    Label {
        id: caption

        textStyle: Theme.type.caption1
        color: Theme.color.secondaryLabel
    }
}
