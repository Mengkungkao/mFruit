#include "icontile.h"

#include <QLinearGradient>
#include <QPainter>

namespace icontile {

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
    return opaque >= total * 0.9;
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

} // namespace icontile
