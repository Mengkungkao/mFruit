// How every lock window looks: dark, as the login screen, with the person's
// accent colour and their choices on Settings' Accessibility page.
import QtQuick
import MFruit

Item {
    id: look

    // GNOME's name of it; "" when GNOME's settings are not installed.
    property string accent: ""

    Component.onCompleted: Theme.colorScheme = Qt.ColorScheme.Dark

    AccessChoices {
        id: access
    }

    Binding {
        target: Theme
        property: "accent"
        value: look.accent
        when: look.accent !== ""
    }
    Binding {
        target: Theme
        property: "textScale"
        value: access.textScale
    }
    Binding {
        target: Theme
        property: "highContrast"
        value: true
        when: access.highContrast
    }
    Binding {
        target: Theme
        property: "reduceMotion"
        value: true
        when: access.reduceMotion
    }
}
