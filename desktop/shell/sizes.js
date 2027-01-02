// Sizes shared by the shell's surfaces.
.pragma library

// How big an app's icon is, on the home screen and in the dock alike, so the
// two match until another size is chosen for either (DeskChoices): about a twentieth of the screen's shorter side, 56 pixels on a
// 1080-line screen, from 40 to 72.
function appIcon(width, height) {
    return Math.max(40, Math.min(72, Math.round(Math.min(width, height) * 0.052)));
}

// The status bar: about 3.5% of the screen's shorter side, 38 pixels on a
// 1080-line screen, from 32 to 44; its text and glyphs grow with it. On a
// screen for fingers (touch) it is always 44: such a screen is small, and a
// bar of 32 pixels on one is about 3 mm.
function statusBar(width, height, touch) {
    return touch ? 44 : Math.max(32, Math.min(44, Math.round(Math.min(width, height) * 0.035)));
}

function statusText(barHeight) {
    return Math.max(13, Math.min(16, Math.round(barHeight * 0.37)));
}

function statusGlyph(barHeight) {
    return Math.max(16, Math.min(20, Math.round(barHeight * 0.47)));
}
