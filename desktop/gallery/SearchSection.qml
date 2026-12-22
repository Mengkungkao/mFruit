// SearchField: empty, with text, disabled, and filtering a list.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Column {
    spacing: Theme.space.xl

    SectionHeader {
        width: parent.width
        title: "Search fields"
        subtitle: "SearchField: a magnifier and a placeholder; once something is typed, a button that clears it. Escape clears too."
    }

    Flow {
        width: parent.width
        spacing: Theme.space.xl

        Caption {
            text: "Empty"

            SearchField {
                width: 280
            }
        }
        Caption {
            text: "With text"

            SearchField {
                width: 280
                text: "Thonny"
            }
        }
        Caption {
            text: "Disabled"

            SearchField {
                width: 280
                enabled: false
            }
        }
    }

    Column {
        width: Math.min(parent.width, 480)
        spacing: Theme.space.md

        SearchField {
            id: filter

            width: parent.width
            placeholderText: "Search apps"
        }

        GroupedList {
            width: parent.width
            footer: shown.count === 0 ? "No app matches “" + filter.text + "”." : ""

            Repeater {
                id: shown

                model: ["Chromium", "File Manager", "Terminal", "Text Editor", "Thonny"]
                    .filter(name => name.toLowerCase().indexOf(filter.text.toLowerCase()) >= 0)

                ListRow {
                    required property string modelData

                    text: modelData
                    glyph: "search"
                    glyphColor: Theme.color.gray
                }
            }
        }
    }
}
