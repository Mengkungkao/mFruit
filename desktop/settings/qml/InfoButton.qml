// The (i) at the end of a row, which opens the details of what the row is
// about. As wide as a finger; end is how far it reaches past its glyph, so
// that a row can line the glyph up with the other rows' ends.
//
//     InfoButton { of: row.text; height: row.height; onChosen: details.open() }
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import MFruit

T.AbstractButton {
    id: button

    // What the details are about, for screen readers.
    property string of: ""
    readonly property real end: (width - glyph.size) / 2

    signal chosen()

    width: Theme.space.touchTarget
    focusPolicy: Qt.TabFocus
    Accessible.role: Accessible.Button
    Accessible.name: "Details of " + of
    onClicked: chosen()
    Keys.onReturnPressed: chosen()
    Keys.onEnterPressed: chosen()

    Glyph {
        id: glyph

        anchors.centerIn: parent
        name: "info"
        size: 22
        color: Theme.color.accent
        opacity: button.down ? 0.4 : 1
    }
    Rectangle {
        anchors.centerIn: parent
        width: glyph.size + 2 * Theme.space.xs
        height: width
        radius: width / 2
        color: "transparent"
        border.width: 2
        border.color: Theme.color.focusRing
        visible: button.visualFocus
    }
}
