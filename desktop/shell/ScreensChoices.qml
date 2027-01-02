// Control Centre's choices for how several screens work together: a button
// with a picture for each, two in a row, the one in use marked. One tap
// chooses.
//
//     ScreensChoices {
//         arrangements: Displays.arrangements
//         screens: Displays.shapes
//         onChosen: value => Displays.arrange(value)
//     }
//
// Tab stops here once, at the one in use; the left and right arrow keys go
// along the others, up and down to the other row, and Space or Enter chooses.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Item {
    id: tile

    // Each has value, text, detail, current and possible.
    property var arrangements: []
    // Their shapes and places, for the pictures.
    property var screens: []
    // Where the keyboard is.
    property int at: 0
    property int gap: Theme.space.sm
    readonly property int rows: Math.ceil(arrangements.length / 2)
    readonly property real cellWidth: (width - gap) / 2
    readonly property real cellHeight: (height - (rows - 1) * gap) / Math.max(1, rows)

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

    // To the one above or below.
    function jump(by: int) {
        if (arrangements[at + by]?.possible)
            at += by;
    }

    implicitWidth: 324
    implicitHeight: rows * 96 + Math.max(0, rows - 1) * gap
    activeFocusOnTab: true
    onActiveFocusChanged: at = Math.max(0, arrangements.findIndex(arrangement => arrangement.current))

    Accessible.role: Accessible.Grouping
    Accessible.name: qsTr("Screens")
    Keys.onLeftPressed: step(-1)
    Keys.onRightPressed: step(1)
    Keys.onUpPressed: jump(-2)
    Keys.onDownPressed: jump(2)
    Keys.onSpacePressed: choose(at)
    Keys.onReturnPressed: choose(at)
    Keys.onEnterPressed: choose(at)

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
            x: index % 2 * (tile.cellWidth + tile.gap)
            y: Math.floor(index / 2) * (tile.cellHeight + tile.gap)
            width: tile.cellWidth
            height: tile.cellHeight
            opacity: info.possible ? 1 : 0.45

            Accessible.role: Accessible.RadioButton
            Accessible.name: text
            Accessible.checkable: true
            Accessible.checked: checked
            Accessible.onPressAction: tile.choose(index)

            CentreSurface {
                anchors.fill: parent
            }
            Rectangle {
                readonly property bool focused: tile.activeFocus && tile.at === choice.index

                anchors.fill: parent
                radius: Theme.radius.panel
                color: area.pressed ? Theme.color.highlight : "transparent"
                border.width: focused ? 4 : choice.checked ? 2 : 0
                border.color: focused ? Theme.color.focusRing : Theme.color.accent
            }
            Column {
                anchors.centerIn: parent
                width: parent.width - 2 * Theme.space.xs
                spacing: Theme.space.xxs

                ScreensPicture {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.round(Math.max(56, Math.min(104, choice.height * 0.72)))
                    // Leaves room for the name and two lines of why not.
                    height: Math.min(implicitHeight, Math.round(choice.height * 0.36))
                    screens: tile.screens
                    arrangement: choice.info.value.split(":")[0]
                    one: choice.index - 2
                }
                Label {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    textStyle: Theme.type.subheadline
                    emphasized: true
                    elide: Text.ElideRight
                    text: choice.text
                }
                // Why not, where it is not possible.
                Label {
                    objectName: "why"
                    width: parent.width
                    visible: text !== ""
                    horizontalAlignment: Text.AlignHCenter
                    textStyle: Theme.type.caption1
                    color: Theme.color.secondaryLabel
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    text: choice.info.possible ? "" : choice.info.detail ?? ""
                }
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
