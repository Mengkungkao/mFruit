// GroupedList and ListRow: a settings list with icons, values and
// chevrons, and a list of choices with a checkmark.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Column {
    id: section

    property int textSize: 1

    spacing: Theme.space.xl

    SectionHeader {
        width: parent.width
        title: "Lists"
        subtitle: "GroupedList and ListRow: rows on a rounded card, a line between them, a header above and a note "
                  + "below. Rows take an icon, a subtitle, a value and an accessory: chevron, checkmark or toggle."
    }

    Row {
        width: parent.width
        spacing: Theme.space.xl

        GroupedList {
            width: (parent.width - Theme.space.xl) / 2
            header: "Settings"
            footer: "Rows with a chevron open another screen."

            ListRow {
                text: "Wi-Fi"
                glyph: "wifi"
                glyphColor: Theme.color.blue
                value: "Home"
                accessory: ListRow.Chevron
            }
            ListRow {
                text: "Bluetooth"
                glyph: "bluetooth"
                glyphColor: Theme.color.cyan
                value: "On"
                accessory: ListRow.Chevron
            }
            ListRow {
                text: "Notifications"
                subtitle: "Banners, sounds, badges"
                glyph: "bell"
                glyphColor: Theme.color.red
                accessory: ListRow.Chevron
            }
            ListRow {
                text: "Display"
                glyph: "sun"
                glyphColor: Theme.color.orange
                accessory: ListRow.Chevron
            }
        }

        GroupedList {
            width: (parent.width - Theme.space.xl) / 2
            header: "Text size"
            footer: "One choice: tap a row to check it."

            Repeater {
                model: ["Small", "Medium", "Large"]

                ListRow {
                    required property int index
                    required property string modelData

                    text: modelData
                    accessory: ListRow.Checkmark
                    checked: section.textSize === index
                    onClicked: section.textSize = index
                }
            }
        }
    }
}
