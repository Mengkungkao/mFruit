// ControlCentreTile over the wallpaper, as Control Centre lays them out.
import QtQuick
import MFruit

Column {
    spacing: Theme.space.xl

    SectionHeader {
        width: parent.width
        title: "Control Centre"
        subtitle: "ControlCentreTile: buttons, wide buttons with a title, and levels that fill from the bottom, on the "
                  + "regular material over the blurred wallpaper. The moon here switches the Gallery to dark."
    }

    Stage {
        id: stage

        width: Math.min(parent.width, 720)
        height: 2 * 72 + Theme.space.sm + 2 * Theme.space.xxl
        wallpaper: true

        Item {
            id: tiles

            x: (stage.width - width) / 2
            y: Theme.space.xxl
            width: 2 * 72 + Theme.space.sm + 3 * (72 + Theme.space.sm)
            height: 2 * 72 + Theme.space.sm

            ControlCentreTile {
                kind: ControlCentreTile.Wide
                glyph: "wifi"
                title: "Wi-Fi"
                subtitle: checked ? "Home" : "Off"
                checked: true
                backdrop: stage.backdrop
                backdropOffset: Qt.point(tiles.x + x, tiles.y + y)
            }
            ControlCentreTile {
                y: 72 + Theme.space.sm
                kind: ControlCentreTile.Wide
                glyph: "bluetooth"
                title: "Bluetooth"
                subtitle: checked ? "On" : "Off"
                backdrop: stage.backdrop
                backdropOffset: Qt.point(tiles.x + x, tiles.y + y)
            }
            ControlCentreTile {
                id: darkTile

                x: 2 * 72 + 2 * Theme.space.sm
                glyph: "moon"
                backdrop: stage.backdrop
                backdropOffset: Qt.point(tiles.x + x, tiles.y + y)
                onToggled: Theme.colorScheme = checked ? Qt.ColorScheme.Dark : Qt.ColorScheme.Light

                Binding on checked {
                    value: Theme.dark
                }
            }
            ControlCentreTile {
                x: 2 * 72 + 2 * Theme.space.sm
                y: 72 + Theme.space.sm
                glyph: "bell"
                checked: true
                backdrop: stage.backdrop
                backdropOffset: Qt.point(tiles.x + x, tiles.y + y)
            }
            ControlCentreTile {
                x: 3 * 72 + 3 * Theme.space.sm
                kind: ControlCentreTile.Slider
                glyph: "sun"
                value: 0.7
                backdrop: stage.backdrop
                backdropOffset: Qt.point(tiles.x + x, tiles.y + y)
            }
            ControlCentreTile {
                x: 4 * 72 + 4 * Theme.space.sm
                kind: ControlCentreTile.Slider
                glyph: "speaker"
                value: 0.35
                backdrop: stage.backdrop
                backdropOffset: Qt.point(tiles.x + x, tiles.y + y)
            }
        }
    }
}
