// The heading of a column: a click orders the list by it, another one turns
// the order round. A chevron says which column it is, and which way.
import QtQuick
import QtQuick.Templates as T
import MFruit

T.AbstractButton {
    id: heading

    property bool ordered: false
    property bool descending: false
    // Over figures, which are at the right of their column.
    property bool overFigures: false

    implicitWidth: implicitContentWidth
    implicitHeight: 32
    focusPolicy: Qt.TabFocus

    Accessible.role: Accessible.ColumnHeader
    Accessible.name: text
    Accessible.description: !ordered ? "" : descending ? "in descending order" : "in ascending order"

    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    contentItem: Item {
        implicitWidth: label.implicitWidth + 16

        Label {
            id: label

            x: heading.overFigures ? parent.width - implicitWidth - 16 : 0
            anchors.verticalCenter: parent.verticalCenter
            textStyle: Theme.type.footnote
            emphasized: heading.ordered
            color: heading.ordered || heading.down ? Theme.color.label : Theme.color.secondaryLabel
            text: heading.text
        }
        Glyph {
            objectName: "arrow"
            anchors.left: label.right
            anchors.leftMargin: 2
            anchors.verticalCenter: parent.verticalCenter
            visible: heading.ordered
            name: "chevronDown"
            size: 12
            weight: 2.4
            rotation: heading.descending ? 0 : 180
            color: Theme.color.label
        }
    }

    background: Rectangle {
        anchors.fill: parent
        anchors.leftMargin: -Theme.space.xxs
        anchors.rightMargin: -Theme.space.xxs
        radius: Theme.radius.xs
        color: "transparent"
        border.width: heading.visualFocus ? 2 : 0
        border.color: Theme.color.focusRing
    }
}
