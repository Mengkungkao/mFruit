// The three materials over a wallpaper that was blurred once, and their
// fallback colours over app content, where there is no blurred wallpaper.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import "tokens.js" as Tokens

Column {
    spacing: Theme.space.xl

    SectionHeader {
        width: parent.width
        title: "Materials"
        subtitle: "Thin, regular and thick. The wallpaper is blurred once (radius " + Theme.material.blurRadius
                  + ", saturation +" + Theme.material.saturation + ") and the result is kept: nothing blurs live."
    }

    Item {
        id: stage

        width: parent.width
        height: 300
        clip: true

        Wallpaper {
            id: wallpaper

            anchors.fill: parent
        }

        BlurredBackdrop {
            id: blurredWallpaper

            source: wallpaper
        }

        Row {
            id: cards

            x: Theme.space.xl
            y: Theme.space.xl
            spacing: Theme.space.md

            Repeater {
                model: Theme.material.all

                MaterialRect {
                    id: card

                    required property MaterialStyle modelData

                    width: (stage.width - 2 * Theme.space.xl - 2 * Theme.space.md) / 3
                    height: stage.height - 2 * Theme.space.xl
                    radius: Theme.radius.panel
                    material: modelData
                    backdrop: blurredWallpaper.texture
                    backdropOffset: Qt.point(cards.x + x, cards.y + y)

                    Column {
                        x: Theme.space.md
                        y: Theme.space.md
                        spacing: Theme.space.xxs

                        Label {
                            textStyle: Theme.type.title3
                            text: card.modelData.name
                        }
                        Label {
                            textStyle: Theme.type.footnote
                            color: Theme.color.secondaryLabel
                            text: "tint " + Tokens.hex(card.modelData.tint)
                        }
                        Label {
                            textStyle: Theme.type.footnote
                            color: Theme.color.secondaryLabel
                            text: "border " + Tokens.hex(card.modelData.border)
                        }
                    }
                }
            }
        }
    }

    Label {
        textStyle: Theme.type.headline
        text: "Fallbacks, over an app"
    }

    Item {
        id: app

        width: parent.width
        height: 200
        clip: true

        // App content: rows of text under the surfaces.
        Rectangle {
            anchors.fill: parent
            color: Theme.color.background

            Column {
                x: Theme.space.md
                y: Theme.space.xs

                Repeater {
                    model: 8

                    Label {
                        required property int index

                        textStyle: Theme.type.body
                        color: index % 2 ? Theme.color.secondaryLabel : Theme.color.label
                        text: "Row " + (index + 1) + " of an app, under the surfaces"
                    }
                }
            }
        }

        Row {
            x: Theme.space.xl
            y: Theme.space.xl
            spacing: Theme.space.md

            Repeater {
                model: Theme.material.all

                MaterialRect {
                    id: fallbackCard

                    required property MaterialStyle modelData

                    width: (app.width - 2 * Theme.space.xl - 2 * Theme.space.md) / 3
                    height: app.height - 2 * Theme.space.xl
                    radius: Theme.radius.panel
                    material: modelData

                    Column {
                        x: Theme.space.md
                        y: Theme.space.md
                        spacing: Theme.space.xxs

                        Label {
                            textStyle: Theme.type.title3
                            text: fallbackCard.modelData.name
                        }
                        Label {
                            textStyle: Theme.type.footnote
                            color: Theme.color.secondaryLabel
                            text: "fallback " + Tokens.hex(fallbackCard.modelData.fallback)
                        }
                    }
                }
            }
        }
    }
}
