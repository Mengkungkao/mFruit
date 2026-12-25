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

    // The accents a person can choose; tap one to see the page in it.
    Column {
        width: parent.width
        spacing: Theme.space.sm

        Label {
            textStyle: Theme.type.headline
            text: "Accents"
        }
        Row {
            spacing: Theme.space.md

            Repeater {
                model: Theme.accents

                Rectangle {
                    id: swatch

                    required property AccentColors modelData
                    readonly property bool chosen: Theme.accent === modelData.name

                    width: 40
                    height: 40
                    radius: 20
                    color: "transparent"
                    border.width: chosen ? 3 : 0
                    border.color: modelData.accent

                    Accessible.role: Accessible.RadioButton
                    Accessible.name: modelData.name
                    Accessible.checked: chosen

                    Rectangle {
                        anchors.centerIn: parent
                        width: 28
                        height: 28
                        radius: 14
                        color: swatch.modelData.accent
                    }
                    TapHandler {
                        onTapped: Theme.accent = swatch.modelData.name
                    }
                }
            }
        }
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
