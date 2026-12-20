// The colour tokens of one appearance, light or dark. Theme.qml makes the
// two; read the one in use as Theme.color. Every token is required, so a
// palette that misses one does not load.
import QtQuick

QtObject {
    required property bool dark

    // Backgrounds. The plain set is for screens and lists; the grouped set is
    // for grouped lists, where rows sit on cards over a tinted background.
    required property color background
    required property color secondaryBackground
    required property color tertiaryBackground
    required property color groupedBackground
    required property color secondaryGroupedBackground
    required property color tertiaryGroupedBackground

    // Text and symbols, in four levels of emphasis. The lower levels are
    // translucent, so they read the same on any background of the palette.
    required property color label
    required property color secondaryLabel
    required property color tertiaryLabel
    required property color quaternaryLabel
    required property color placeholder
    required property color link

    // Translucent fills for controls: the track of an off switch, a slider's
    // groove, the background of a search field or a segmented control.
    required property color fill
    required property color secondaryFill
    required property color tertiaryFill
    required property color quaternaryFill

    // Lines between rows. The plain one is translucent; the opaque one hides
    // what is under it.
    required property color separator
    required property color opaqueSeparator

    // The tint of buttons, switches and links, and the text on it.
    required property color accent
    required property color accentLabel

    // States, safe for text on the backgrounds.
    required property color success
    required property color warning
    required property color danger
    required property color info

    // Hues for icons, charts and tags. Not for text.
    required property color red
    required property color orange
    required property color yellow
    required property color green
    required property color mint
    required property color teal
    required property color cyan
    required property color blue
    required property color indigo
    required property color purple
    required property color pink
    required property color brown
    required property color gray

    // The overlay on a pressed row or button, selected text, the keyboard
    // focus ring, drop shadows, and the dimming behind a sheet or an alert.
    required property color highlight
    required property color selection
    required property color focusRing
    required property color shadow
    required property color scrim
}
