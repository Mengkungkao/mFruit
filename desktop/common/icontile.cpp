#include "icontile.h"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>

#include <cmath>

using namespace Qt::StringLiterals;

namespace icontile {

namespace {

// The corner, in parts of the side: Theme.radius.iconRatio.
constexpr qreal cornerRatio = 0.2237;

// outlines.js, for a square: a quarter of a superellipse at each corner, which
// goes through the point where a round corner has its middle.
QPainterPath squircle(const QRectF &square)
{
    const qreal side = square.width();
    const qreal extent = qMin(1.5287 * cornerRatio * side, side / 2);
    const qreal corner = qMin(cornerRatio * side, extent / 1.5287);
    const qreal n = M_LN2 / -std::log(1 - corner * (1 - M_SQRT1_2) / extent);
    constexpr int steps = 24;
    QPolygonF points;
    // From the end of each corner's curve to its other end, clockwise.
    const auto add = [&](qreal x, qreal y, qreal dx, qreal dy, bool back) {
        for (int k = 0; k <= steps; ++k) {
            const qreal t = qreal(back ? steps - k : k) / steps * M_PI_2;
            points << QPointF(x + dx * extent * (1 - std::pow(std::cos(t), 2 / n)),
                              y + dy * extent * (1 - std::pow(std::sin(t), 2 / n)));
        }
    };
    add(square.left(), square.top(), 1, 1, false);
    add(square.right(), square.top(), -1, 1, true);
    add(square.right(), square.bottom(), -1, -1, false);
    add(square.left(), square.bottom(), 1, -1, true);
    QPainterPath path;
    path.addPolygon(points);
    path.closeSubpath();
    return path;
}

} // namespace

bool fullBleed(const QImage &picture)
{
    if (picture.isNull())
        return false;
    if (!picture.hasAlphaChannel())
        return true;
    // Looked at 64 pixels square: the band from 6 to 14 per cent in from
    // each side, its middle half along the side.
    const int n = 64;
    const QImage small = picture.scaled(n, n, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                             .convertToFormat(QImage::Format_ARGB32);
    int opaque = 0;
    int total = 0;
    const int from = qRound(n * 0.06), to = qRound(n * 0.14);
    for (int depth = from; depth < to; ++depth) {
        for (int along = n / 4; along < n - n / 4; ++along) {
            for (const QPoint &p : {QPoint(along, depth), QPoint(along, n - 1 - depth), QPoint(depth, along),
                                    QPoint(n - 1 - depth, along)}) {
                ++total;
                if (qAlpha(small.pixel(p)) >= 192)
                    ++opaque;
            }
        }
    }
    if (opaque < total * 0.9)
        return false;
    // A round logo drawn to the edges fills that band too, but leaves its
    // corners empty, where a rounded square (even one rounded to 40 per
    // cent) is filled: 12 per cent in from each corner, along the diagonal.
    const int c = qRound(n * 0.12);
    for (const QPoint &corner : {QPoint(c, c), QPoint(n - 1 - c, c), QPoint(c, n - 1 - c), QPoint(n - 1 - c, n - 1 - c)}) {
        int alpha = 0;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                alpha += qAlpha(small.pixel(corner + QPoint(dx, dy)));
        if (alpha < 9 * 192)
            return false;
    }
    return true;
}

QImage tile(const QImage &picture, int side)
{
    QImage out(side, side, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    if (picture.isNull() || side <= 0)
        return out;
    QPainter painter(&out);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.setRenderHint(QPainter::Antialiasing);
    const QSizeF size = picture.size();
    if (fullBleed(picture)) {
        // Covers the tile, keeping its shape.
        const qreal s = qMax(side / size.width(), side / size.height());
        const QSizeF drawn = size * s;
        painter.drawImage(QRectF(QPointF((side - drawn.width()) / 2, (side - drawn.height()) / 2), drawn), picture);
        return out;
    }
    QLinearGradient plate(0, 0, 0, side);
    plate.setColorAt(0, plateTop);
    plate.setColorAt(1, plateBottom);
    painter.fillRect(QRectF(0, 0, side, side), plate);
    // Fits in the middle, keeping its shape.
    const qreal box = side * inset;
    const qreal s = qMin(box / size.width(), box / size.height());
    const QSizeF drawn = size * s;
    painter.drawImage(QRectF(QPointF((side - drawn.width()) / 2, (side - drawn.height()) / 2), drawn), picture);
    return out;
}

QImage shaped(const QImage &tile, bool dark)
{
    QImage out(tile.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    if (tile.isNull())
        return out;
    QPainter painter(&out);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF square(QPointF(0, 0), QSizeF(tile.size()));
    painter.fillPath(squircle(square), QBrush(tile));
    constexpr qreal hairline = 2;
    constexpr qreal half = hairline / 2;
    painter.setPen(QPen(dark ? QColor::fromRgbF(1, 1, 1, 0.14f) : QColor::fromRgbF(0, 0, 0, 0.12f), hairline));
    painter.drawPath(squircle(square.adjusted(half, half, -half, -half)));
    return out;
}

Request request(const QString &id)
{
    const auto asked = [&id](QLatin1StringView end) { return id.endsWith(end) ? id.chopped(end.size()) : QString(); };
    if (const QString icon = asked("?shape=light"_L1); !icon.isEmpty())
        return {icon, Shape::Light};
    if (const QString icon = asked("?shape=dark"_L1); !icon.isEmpty())
        return {icon, Shape::Dark};
    return {id, Shape::Plain};
}

QImage tile(const QImage &picture, int side, Shape shape)
{
    const QImage plain = tile(picture, side);
    return shape == Shape::Plain ? plain : shaped(plain, shape == Shape::Dark);
}

} // namespace icontile
