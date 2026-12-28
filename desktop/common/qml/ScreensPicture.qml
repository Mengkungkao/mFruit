// A small picture of two screens and how they work together: one window
// across both (extend), the same window on each (duplicate), or one of them
// alone (only), with its number, and the other dark.
//
//     ScreensPicture { width: 120; arrangement: "only"; one: 1 }
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Item {
    id: picture

    // "extend", "duplicate" or "only".
    property string arrangement: "extend"
    // Which one is on, with "only": 0 or 1.
    property int one: 0
    readonly property real gap: Math.round(width * 0.06)
    readonly property real screenWidth: Math.floor((width - gap) / 2)
    readonly property real screenHeight: Math.round(screenWidth * 0.64)

    implicitWidth: 120
    implicitHeight: screenHeight + stand
    readonly property real stand: Math.max(3, Math.round(width * 0.05))

    Repeater {
        model: 2

        delegate: Item {
            id: screen

            required property int index
            readonly property bool on: picture.arrangement !== "only" || index === picture.one

            x: index * (picture.screenWidth + picture.gap)
            width: picture.screenWidth
            height: picture.height
            opacity: on ? 1 : 0.45

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                y: picture.screenHeight
                width: Math.round(parent.width * 0.36)
                height: picture.stand
                color: Theme.color.tertiaryLabel
            }
            Rectangle {
                width: parent.width
                height: picture.screenHeight
                radius: Math.max(3, Math.round(parent.width * 0.07))
                color: screen.on ? Theme.color.accent : "transparent"
                border.width: 1.5
                border.color: screen.on ? Theme.color.accent : Theme.color.tertiaryLabel
            }
            // What is on it.
            Item {
                anchors.fill: parent
                anchors.bottomMargin: picture.stand
                clip: true
                visible: screen.on

                Label {
                    objectName: "number"
                    anchors.horizontalCenter: parent.horizontalCenter
                    height: picture.screenHeight
                    visible: picture.arrangement === "only"
                    color: Theme.color.accentLabel
                    font.pixelSize: Math.round(picture.screenHeight * 0.64)
                    emphasized: true
                    text: screen.index + 1
                }
                Rectangle {
                    readonly property real across: picture.arrangement === "extend"
                                                   ? picture.width / 2 - screen.x : screen.width / 2

                    visible: picture.arrangement !== "only"
                    x: Math.round(across - width / 2)
                    y: Math.round(picture.screenHeight * 0.26)
                    width: Math.round(picture.screenWidth * (picture.arrangement === "extend" ? 1 : 0.6))
                    height: Math.round(picture.screenHeight * 0.5)
                    radius: 2
                    color: Theme.color.accentLabel
                }
            }
        }
    }
}
