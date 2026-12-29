// How the wheel of a mouse scrolls in mFruit Store's window.
#pragma once

namespace wheel {

// One click goes 120 pixels, a row of apps and a half, and takes a sixth of a
// second for it; quick turns add up. Qt's own is 72 pixels in a tenth of a
// second, less than a row, in jerks. After the QGuiApplication, and before the
// first page is made.
void setUp();

} // namespace wheel
