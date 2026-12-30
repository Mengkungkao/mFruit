// Control Centre's tile for how several screens work together: a picture for
// each choice beside the others, the one in use marked. One tap chooses.
//
//     ScreensTile { arrangements: Displays.arrangements; onChosen: value => Displays.arrange(value) }
//
// Tab stops here once, at the one in use; the left and right arrow keys go
// along the others, and Space or Enter chooses.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Item {
    id: tile

    // Each has value, text, detail, current and possible.
    property var arrangements: []
    property Item backdrop: null
    property point backdropOffset: Qt.point(0, 0)
    // Where the keyboard is.
    property int at: 0
    readonly property real cell: (width - 2 * Theme.space.xs) / Math.max(1, arrangements.length)

    signal chosen(string value)

    function choose(index: int) {
        const arrangement = arrangements[index];
        if (arrangement !== undefined && arrangement.possible && !arrangement.current)
            chosen(arrangement.value);
    }

    // To the next one that is possible, if there is one on that side.
    function step(by: int) {
        for (let i = at + by; i >= 0 && i < arrangements.length; i += by) {
            if (arrangements[i].possible) {
                at = i;
                return;
            }
        }
    }

    implicitWidth: 324
    implicitHeight: 88
    activeFocusOnTab: true
    onActiveFocusChanged: at = Math.max(0, arrangements.findIndex(arrangement => arrangement.current))

    Accessible.role: Accessible.Grouping
    Accessible.name: qsTr("Screens")
    Keys.onLeftPressed: step(-1)
    Keys.onRightPressed: step(1)
    Keys.onSpacePressed: choose(at)
    Keys.onReturnPressed: choose(at)
    Keys.onEnterPressed: choose(at)

    MaterialRect {
        anchors.fill: parent
        radius: Theme.radius.panel
        material: Theme.material.regular
        backdrop: tile.backdrop
        backdropOffset: tile.backdropOffset
    }

    Repeater {
        // By their number, so that a choice stays when another is made.
        model: tile.arrangements.length

        delegate: Item {
            id: choice

            required property int index
            readonly property var info: tile.arrangements[index]
                                        ?? { value: "", text: "", current: false, possible: false }
            readonly property string text: info.text
            readonly property bool checked: info.current

            objectName: "arrangement-" + info.value
            x: Theme.space.xs + index * tile.cell
            y: Theme.space.xs
            width: tile.cell
            height: tile.height - 2 * Theme.space.xs
            opacity: info.possible ? 1 : 0.4

            Accessible.role: Accessible.RadioButton
            Accessible.name: text
            Accessible.checkable: true
            Accessible.checked: checked
            Accessible.onPressAction: tile.choose(index)

            Rectangle {
                anchors.fill: parent
                radius: Theme.radius.md
                color: area.pressed || choice.checked ? Theme.color.fill : "transparent"
                border.width: tile.activeFocus && tile.at === choice.index ? 2 : 0
                border.color: Theme.color.focusRing
            }
            ScreensPicture {
                id: picture

                anchors.horizontalCenter: parent.horizontalCenter
                y: Theme.space.xs
                width: 56
                arrangement: choice.info.value.split(":")[0]
                one: choice.index - 2
            }
            Label {
                anchors.top: picture.bottom
                anchors.bottom: parent.bottom
                x: 2
                width: parent.width - 4
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                textStyle: Theme.type.caption2
                emphasized: choice.checked
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                text: choice.text
            }
            MouseArea {
                id: area

                anchors.fill: parent
                enabled: choice.info.possible
                onClicked: tile.choose(choice.index)
            }
        }
    }
}
