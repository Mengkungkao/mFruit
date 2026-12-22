// Slider: plain, with glyphs, in steps, disabled and vertical.
import QtQuick
import QtQuick.Templates as T
import MFruit

Column {
    spacing: Theme.space.xl

    SectionHeader {
        width: parent.width
        title: "Sliders"
        subtitle: "Slider: the groove fills with the accent up to the knob. Drag it, or use the arrow keys."
    }

    Flow {
        width: parent.width
        spacing: Theme.space.xl

        Caption {
            text: "Plain, " + Math.round(plain.value * 100) + " %"

            Slider {
                id: plain

                width: 280
                value: 0.4
            }
        }
        Caption {
            text: "With a glyph at each end"

            Slider {
                width: 280
                value: 0.7
                startGlyph: "speaker"
                endGlyph: "sun"
            }
        }
        Caption {
            text: "Steps of 10: " + stepped.value

            Slider {
                id: stepped

                width: 280
                from: 0
                to: 100
                stepSize: 10
                snapMode: T.Slider.SnapAlways
                value: 30
            }
        }
        Caption {
            text: "Disabled"

            Slider {
                width: 280
                value: 0.25
                enabled: false
            }
        }
        Caption {
            text: "Vertical"

            Slider {
                height: 160
                orientation: Qt.Vertical
                value: 0.6
                startGlyph: "speaker"
            }
        }
    }
}
