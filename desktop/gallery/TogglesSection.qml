// Toggle: on its own in every state, and in list rows; and the activity
// indicator.
import QtQuick
import MFruit

Column {
    spacing: Theme.space.xl

    SectionHeader {
        width: parent.width
        title: "Toggles"
        subtitle: "Toggle: on and off, with a snappy spring. Tap, drag the knob, or press Space. "
                  + "In a list, a tap anywhere on the row flips it. ActivityIndicator: something is under way."
    }

    Row {
        spacing: Theme.space.xl

        Caption {
            text: "Off"

            Toggle {}
        }
        Caption {
            text: "On"

            Toggle {
                checked: true
            }
        }
        Caption {
            text: "Off, disabled"

            Toggle {
                enabled: false
            }
        }
        Caption {
            text: "On, disabled"

            Toggle {
                checked: true
                enabled: false
            }
        }
    }

    GroupedList {
        width: Math.min(parent.width, 480)
        header: "In a list"
        footer: "The last row is disabled."

        ListRow {
            width: parent.width
            text: "Wi-Fi"
            glyph: "wifi"
            glyphColor: Theme.color.blue
            accessory: ListRow.Toggle
            checked: true
        }
        ListRow {
            width: parent.width
            text: "Bluetooth"
            glyph: "bluetooth"
            glyphColor: Theme.color.cyan
            accessory: ListRow.Toggle
        }
        ListRow {
            width: parent.width
            text: "Do Not Disturb"
            subtitle: "Silences calls and notifications"
            glyph: "moon"
            glyphColor: Theme.color.indigo
            accessory: ListRow.Toggle
            checked: true
        }
        ListRow {
            width: parent.width
            text: "Airplane Mode"
            accessory: ListRow.Toggle
            enabled: false
        }
    }

    Label {
        textStyle: Theme.type.headline
        text: "Activity indicator"
    }

    // While something is under way, as the login screen does once the
    // password is right.
    Row {
        spacing: Theme.space.xl

        Caption {
            text: "Turning"

            ActivityIndicator {}
        }
        Caption {
            text: "44 px, in the accent"

            ActivityIndicator {
                size: 44
                color: Theme.color.accent
            }
        }
        Caption {
            text: "Stopped"

            ActivityIndicator {
                running: false
            }
        }
    }
}
