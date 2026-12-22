// AlertPanel in its three layouts, and an Alert that opens on a small screen.
import QtQuick
import MFruit

Column {
    spacing: Theme.space.xl

    SectionHeader {
        width: parent.width
        title: "Alerts"
        subtitle: "Alert: a question in the middle of a dimmed screen. Two buttons side by side, one or three and "
                  + "more stacked; the default in bold, a destructive one in red. Escape cancels, Enter picks the default."
    }

    Flow {
        width: parent.width
        spacing: Theme.space.xl

        Caption {
            text: "Two buttons"

            AlertPanel {
                title: "Turn off Wi-Fi?"
                message: "Apps that use the internet stop updating until it is on again."
                buttons: [{ text: "Cancel", role: "cancel" }, { text: "Turn Off", role: "default" }]
            }
        }
        Caption {
            text: "Three buttons, one destructive"

            AlertPanel {
                title: "Save changes to “Notes”?"
                message: "Your changes are lost if you don't save them."
                buttons: [{ text: "Save", role: "default" }, { text: "Don't Save", role: "destructive" },
                          { text: "Cancel", role: "cancel" }]
            }
        }
        Caption {
            text: "One button"

            AlertPanel {
                title: "Battery low"
                message: "5 % left. Connect the charger."
                buttons: [{ text: "OK", role: "default" }]
            }
        }
    }

    Stage {
        width: Math.min(parent.width, 720)
        height: 320

        GroupedList {
            x: Theme.space.xl
            y: Theme.space.xl
            width: parent.width - 2 * Theme.space.xl
            footer: alert.result

            ListRow {
                text: "Delete note"
                glyph: "xmark"
                glyphColor: Theme.color.red
                onClicked: alert.open()
            }
        }

        Alert {
            id: alert

            property string result: "Tap “Delete note” to ask."

            title: "Delete this note?"
            message: "It cannot be brought back."
            buttons: [{ text: "Cancel", role: "cancel" }, { text: "Delete", role: "destructive" }]
            onClicked: index => result = index === 1 ? "Deleted." : "Kept."
        }
    }
}
