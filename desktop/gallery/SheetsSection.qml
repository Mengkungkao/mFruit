// Sheet: open on a small screen, over a list it belongs to.
import QtQuick
import MFruit

Column {
    spacing: Theme.space.xl

    SectionHeader {
        width: parent.width
        title: "Sheets"
        subtitle: "Sheet: a card that slides up with the gentle spring over a dimmed screen. Done accepts; Cancel, "
                  + "Escape, a tap on the dimmed part or a drag down on the title bar closes it. With Reduce Motion it fades."
    }

    Stage {
        width: Math.min(parent.width, 720)
        height: 440

        Column {
            x: Theme.space.xl
            y: Theme.space.xl
            width: parent.width - 2 * Theme.space.xl
            spacing: Theme.space.md

            Label {
                textStyle: Theme.type.title2
                text: "Notes"
            }
            GroupedList {
                width: parent.width
                footer: sheet.result

                ListRow {
                    text: "New note"
                    glyph: "checkmark"
                    glyphColor: Theme.color.orange
                    accessory: ListRow.Chevron
                    onClicked: sheet.open()
                }
                ListRow {
                    text: "Shopping"
                    value: "Today"
                }
                ListRow {
                    text: "Ideas for the garden"
                    value: "Monday"
                }
            }
        }

        Sheet {
            id: sheet

            property string result: "Tap “New note” to open the sheet."

            title: "New Note"
            cancelText: "Cancel"
            doneText: "Done"
            detent: 0.72
            opened: true
            onAccepted: result = "Done: the note was kept."
            onRejected: result = "Cancelled."

            Column {
                x: Theme.space.md
                width: parent.width - 2 * Theme.space.md
                spacing: Theme.space.md

                SearchField {
                    width: parent.width
                    placeholderText: "Title"
                }
                GroupedList {
                    width: parent.width

                    ListRow {
                        text: "Pin to the top"
                        accessory: ListRow.Toggle
                        checked: true
                    }
                    ListRow {
                        text: "Remind me"
                        value: "Tomorrow"
                        accessory: ListRow.Chevron
                    }
                }
            }
        }
    }
}
