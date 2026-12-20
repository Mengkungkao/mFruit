// The type scale: each style with a sample, and body text on the 4-pixel grid.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Column {
    id: typeSection

    spacing: Theme.space.xl

    function weightName(weight) {
        switch (weight) {
        case Font.Normal:
            return "Regular";
        case Font.Medium:
            return "Medium";
        case Font.DemiBold:
            return "SemiBold";
        case Font.Bold:
            return "Bold";
        case Font.ExtraBold:
            return "ExtraBold";
        default:
            return String(weight);
        }
    }

    SectionHeader {
        width: parent.width
        title: "Type"
        subtitle: "Inter, with Inter Display from 20 pixels up. Size / line height in pixels, then the letter spacing."
    }

    Rectangle {
        width: parent.width
        height: styles.height + 2 * Theme.space.xs
        radius: Theme.radius.card
        color: Theme.color.secondaryGroupedBackground

        Column {
            id: styles

            y: Theme.space.xs
            width: parent.width

            Repeater {
                model: Theme.type.all

                Item {
                    id: styleRow

                    required property int index
                    required property TextStyle modelData

                    width: styles.width
                    height: Math.max(Theme.space.touchTarget, sample.height + 2 * Theme.space.sm)

                    Label {
                        x: Theme.space.md
                        width: 120
                        anchors.verticalCenter: parent.verticalCenter
                        textStyle: Theme.type.footnote
                        color: Theme.color.secondaryLabel
                        text: styleRow.modelData.name
                    }
                    Label {
                        id: sample

                        x: 140
                        width: parent.width - x - 300
                        anchors.verticalCenter: parent.verticalCenter
                        textStyle: styleRow.modelData
                        elide: Text.ElideRight
                        text: "Fresh fruit at sunrise"
                    }
                    Label {
                        anchors.right: parent.right
                        anchors.rightMargin: Theme.space.md
                        anchors.verticalCenter: parent.verticalCenter
                        width: 280
                        horizontalAlignment: Text.AlignRight
                        textStyle: Theme.type.caption1
                        color: Theme.color.secondaryLabel
                        text: styleRow.modelData.family + " " + typeSection.weightName(styleRow.modelData.weight)
                              + " · " + styleRow.modelData.pixelSize + " / " + styleRow.modelData.lineHeight
                              + " · " + styleRow.modelData.letterSpacing.toFixed(2)
                    }
                    Rectangle {
                        visible: styleRow.index > 0
                        x: Theme.space.md
                        width: parent.width - Theme.space.md
                        height: 1
                        color: Theme.color.separator
                    }
                }
            }
        }
    }

    Label {
        textStyle: Theme.type.headline
        text: "Body text on the grid"
    }

    Rectangle {
        width: parent.width
        height: paragraph.height + 2 * Theme.space.md
        radius: Theme.radius.card
        color: Theme.color.secondaryGroupedBackground
        clip: true

        // One line every 4 pixels, stronger every 20 (a body line).
        Repeater {
            model: Math.floor((paragraph.height) / 4) + 1

            Rectangle {
                required property int index

                x: Theme.space.md
                y: Theme.space.md + index * 4
                width: parent.width - 2 * Theme.space.md
                height: 1
                color: index % 5 === 0 ? Theme.color.tertiaryFill : Theme.color.quaternaryFill
            }
        }

        Label {
            id: paragraph

            x: Theme.space.md
            y: Theme.space.md
            width: Math.min(parent.width - 2 * Theme.space.md, 640)
            wrapMode: Text.WordWrap
            textStyle: Theme.type.body
            text: "mFruit OS runs on a Raspberry Pi. Body text is Inter at 15 pixels on 20-pixel lines, "
                  + "so every line, gap and control lands on the same 4-pixel grid. Titles use Inter Display, "
                  + "which is drawn tighter for large sizes, and the spacing between letters shrinks as the "
                  + "size grows."
        }
    }
}
