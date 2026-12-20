// The three translucent materials, from the most see-through to the most
// solid, and how the wallpaper under them is blurred.
//
// The Raspberry Pi's GPU cannot blur live at 60 frames a second. So the
// wallpaper is blurred once, when it is set, and kept (BlurredBackdrop);
// panels and the dock show the part of it under them, with a tint on top.
import QtQuick

QtObject {
    // The status bar and the dock: the wallpaper shows most.
    required property MaterialStyle thin
    // Control Centre, notification banners, the app switcher.
    required property MaterialStyle regular
    // Sheets, alerts and menus, where the text matters most.
    required property MaterialStyle thick

    // How BlurredBackdrop blurs the wallpaper: the blur radius in pixels and
    // the extra colour saturation that keeps the blur from looking grey.
    readonly property int blurRadius: 64
    readonly property real saturation: 0.4

    // Every material, most see-through first, for galleries and tests.
    readonly property list<MaterialStyle> all: [thin, regular, thick]
}
