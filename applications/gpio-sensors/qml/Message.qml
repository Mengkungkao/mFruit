// A sentence in the middle of a page, with a smaller one under it.
import QtQuick
import MFruit

Column {
    id: message

    property string text: ""
    property string detail: ""

    spacing: Theme.space.xs

    Label {
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        textStyle: Theme.type.title3
        text: message.text
    }
    Label {
        width: parent.width
        visible: message.detail !== ""
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        color: Theme.color.secondaryLabel
        text: message.detail
    }
}
