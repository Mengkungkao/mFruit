// One row of the sidebar: a page, or what search found, with its icon. The
// one whose page is open has a fill and its name in the accent colour, as in
// mFruit Store's sidebar.
import QtQuick
import QtQuick.Templates as T
import MFruit

T.AbstractButton {
    id: row

    property string subtitle: ""
    property string glyph: ""
    property color glyphColor: Theme.color.gray
    property bool current: false

    implicitHeight: subtitle === "" ? 40 : 52
    leftPadding: Theme.space.xs
    rightPadding: Theme.space.xs
    focusPolicy: Qt.TabFocus

    Accessible.role: Accessible.PageTab
    Accessible.name: text
    Accessible.description: subtitle
    Accessible.selected: current

    background: Rectangle {
        radius: Theme.radius.control + 2
        color: row.down ? Theme.color.secondaryFill : row.current ? Theme.color.tertiaryFill : "transparent"
        border.width: row.visualFocus ? 2 : 0
        border.color: Theme.color.focusRing
    }

    contentItem: Item {
        AppIcon {
            id: icon

            anchors.verticalCenter: parent.verticalCenter
            size: 26
            glyph: row.glyph
            color: row.glyphColor
            // The row takes the taps.
            enabled: false
        }
        Column {
            anchors.verticalCenter: parent.verticalCenter
            x: icon.width + Theme.space.sm
            width: parent.width - x

            Label {
                objectName: "name"

                width: parent.width
                textStyle: Theme.type.body
                emphasized: row.current
                color: row.current ? Theme.color.accent : Theme.color.label
                elide: Text.ElideRight
                text: row.text
            }
            Label {
                width: parent.width
                visible: row.subtitle !== ""
                textStyle: Theme.type.footnote
                color: Theme.color.secondaryLabel
                elide: Text.ElideRight
                text: row.subtitle
            }
        }
    }
}
