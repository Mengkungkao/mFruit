// App icons made to fit mFruit OS's rounded squares. AppIcon clips a picture
// to a squircle; Linux apps' icons come in every shape, most of them a
// figure on nothing (a round logo, a sheet of paper, letters). Clipped as
// they are, they look ragged next to each other. So, as on a Mac for icons
// of another shape:
//
//   - an icon that already fills its square to the edges (full bleed) is
//     scaled to fill the tile;
//   - any other is drawn smaller, in the middle of a light plate that fills
//     the tile, which AppIcon then clips to the squircle, unless it was asked
//     for with that shape.
#pragma once

#include <QColor>
#include <QImage>
#include <QString>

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

// A tile with the outline of Squircle.qml, clear outside it, and just inside
// it the hairline that AppIcon has round a picture, for a light or a dark
// background. AppIcon shows it as it is (shaped), which costs the graphics
// chip far less than a shape for each icon of a list that scrolls. It asks for
// pictures twice the size of the icon: the hairline is two pixels wide.
QImage shaped(const QImage &tile, bool dark);

// What an image provider was asked for: an icon, by its name or path, and the
// shape after it, as in "vlc?shape=light"; Plain without one.
enum class Shape { Plain, Light, Dark };
struct Request
{
    QString icon;
    Shape shape = Shape::Plain;
};
Request request(const QString &id);
// The tile for it.
QImage tile(const QImage &picture, int side, Shape shape);

} // namespace icontile
