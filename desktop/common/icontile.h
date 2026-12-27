// App icons made to fit mFruit OS's rounded squares. AppIcon clips a picture
// to a squircle; Linux apps' icons come in every shape, most of them a
// figure on nothing (a round logo, a sheet of paper, letters). Clipped as
// they are, they look ragged next to each other. So, as on a Mac for icons
// of another shape:
//
//   - an icon that already fills its square to the edges (full bleed) is
//     scaled to fill the tile;
//   - any other is drawn smaller, in the middle of a light plate that fills
//     the tile, which AppIcon then clips to the squircle.
#pragma once

#include <QColor>
#include <QImage>

namespace icontile {

// How much of the tile a figure on a plate takes, side to side.
constexpr qreal inset = 0.74;
// The plate, from top to bottom.
inline const QColor plateTop(0xff, 0xff, 0xff);
inline const QColor plateBottom(0xe9, 0xe9, 0xee);

// Whether the picture fills its square to the edges: nearly all of a band
// just inside each side (leaving out the corners, which a rounded icon
// leaves clear) is opaque, and so is each corner a little way in along the
// diagonal, which a round logo drawn to the edges leaves clear.
bool fullBleed(const QImage &picture);

// The picture as a square tile of side pixels, scaled smoothly up or down.
QImage tile(const QImage &picture, int side);

} // namespace icontile
