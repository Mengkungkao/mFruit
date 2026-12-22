// The wallpaper: for now a soft gradient from the theme's background into
// its accent. The background draws it; the status bar and the dock blur a
// copy once (BlurredBackdrop) and show the part under them.
import QtQuick
import MFruit

Rectangle {
    gradient: Gradient {
        GradientStop { position: 0; color: Theme.color.secondaryBackground }
        GradientStop {
            position: 1
            color: Qt.tint(Theme.color.secondaryBackground,
                           Qt.rgba(Theme.color.accent.r, Theme.color.accent.g, Theme.color.accent.b, 0.35))
        }
    }
}
