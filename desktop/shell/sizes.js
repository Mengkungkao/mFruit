// Sizes shared by the shell's surfaces.
.pragma library

// How big an app's icon is, on the home screen and in the dock alike, so the
// two match: about a twentieth of the screen's shorter side, 56 pixels on a
// 1080-line screen, from 40 to 72.
function appIcon(width, height) {
    return Math.max(40, Math.min(72, Math.round(Math.min(width, height) * 0.052)));
}
