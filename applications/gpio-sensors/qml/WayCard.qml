// One way to see a sensor, to choose from: a drawing, its name, and what one
// gets.
import QtQuick
import QtQuick.Shapes
import QtQuick.Templates as T
import MFruit

T.AbstractButton {
    id: card

    property string about: ""
    // SVG path data on a 24 by 24 grid.
    property string drawing: ""

    implicitHeight: 128
    focusPolicy: Qt.TabFocus
    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.description: about
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    background: Rectangle {
        radius: Theme.radius.card
        color: Theme.color.secondaryGroupedBackground
        border.width: card.visualFocus ? 2 : 0
        border.color: Theme.color.focusRing

        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            visible: card.down
            color: Theme.color.highlight
        }
    }
    contentItem: Item {
        Column {
            x: Theme.space.md
            y: Theme.space.md
            width: parent.width - 2 * x
            spacing: Theme.space.xxs

            Shape {
                width: 32
                height: 32
                preferredRendererType: Shape.CurveRenderer

                ShapePath {
                    scale: Qt.size(32 / 24, 32 / 24)
                    strokeColor: Theme.color.accent
                    strokeWidth: 2
                    capStyle: ShapePath.RoundCap
                    joinStyle: ShapePath.RoundJoin
                    fillColor: "transparent"

                    PathSvg {
                        path: card.drawing
                    }
                }
            }
            Label {
                width: parent.width
                emphasized: true
                elide: Text.ElideRight
                text: card.text
            }
            Label {
                width: parent.width
                textStyle: Theme.type.footnote
                color: Theme.color.secondaryLabel
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
                text: card.about
            }
        }
    }
}
