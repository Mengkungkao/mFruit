// One place to go to in mFruit Store's window: a row of the sidebar, an icon of
// the rail or a tab at the bottom, as layout says.
import QtQuick
import QtQuick.Templates as T
import MFruit

T.AbstractButton {
    id: button

    property string glyph: ""
    // "wide", "medium" or "narrow": see StoreView.
    property string layout: "wide"
    property bool current: false
    readonly property color ink: current ? Theme.color.accent : layout === "wide" ? Theme.color.label
                                                                                   : Theme.color.secondaryLabel

    implicitHeight: layout === "wide" ? 40 : 56
    focusPolicy: Qt.TabFocus

    Accessible.role: Accessible.PageTab
    Accessible.name: text
    Accessible.selected: current

    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    background: Rectangle {
        radius: Theme.radius.control + 2
        color: button.down ? Theme.color.secondaryFill
               : button.current && button.layout !== "narrow" ? Theme.color.tertiaryFill : "transparent"
        border.width: button.visualFocus ? 2 : 0
        border.color: Theme.color.focusRing
    }

    contentItem: Item {
        Glyph {
            x: button.layout === "wide" ? Theme.space.sm : (parent.width - width) / 2
            y: button.layout === "wide" ? (parent.height - height) / 2 : 8
            name: button.glyph
            size: button.layout === "wide" ? 20 : 24
            color: button.ink
        }
        Label {
            x: button.layout === "wide" ? Theme.space.sm + 20 + Theme.space.sm : 0
            y: button.layout === "wide" ? (parent.height - height) / 2 : 36
            width: parent.width - x
            horizontalAlignment: button.layout === "wide" ? Text.AlignLeft : Text.AlignHCenter
            textStyle: button.layout === "wide" ? Theme.type.body : Theme.type.caption2
            emphasized: button.current
            color: button.ink
            elide: Text.ElideRight
            text: button.text
        }
    }
}
