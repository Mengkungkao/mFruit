// The colours that one accent sets, in light or in dark. Theme.qml makes the
// accents a person can choose, once for light and once for dark, and puts the
// one in use (Theme.accent) into Theme.color.
import QtQuick

QtObject {
    // GNOME's name for it, as GSettings' accent-color takes it.
    required property string name

    // The tint of buttons, switches and links: text in it can be read on
    // every background. And the text on it.
    required property color accent
    required property color accentLabel
    // Selected text and the keyboard focus ring, translucent.
    required property color selection
    required property color focusRing
}
