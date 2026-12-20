// Every colour token of the palette in use, by group.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import "tokens.js" as Tokens

Column {
    spacing: Theme.space.xl

    SectionHeader {
        width: parent.width
        title: "Colours"
        subtitle: "The " + (Theme.dark ? "dark" : "light") + " palette. The ratio after a text colour is its "
                  + "WCAG contrast on the background: labels are 4.5:1 or more, except tertiary (3:1) "
                  + "and quaternary, which is for decoration."
    }

    Repeater {
        model: Tokens.colourGroups

        Column {
            id: group

            required property var modelData

            width: parent.width
            spacing: Theme.space.sm

            Label {
                textStyle: Theme.type.headline
                text: group.modelData.title
            }
            Flow {
                width: parent.width
                spacing: Theme.space.sm

                Repeater {
                    model: group.modelData.names

                    Swatch {
                        required property string modelData

                        name: modelData
                        kind: group.modelData.kind
                    }
                }
            }
        }
    }
}
