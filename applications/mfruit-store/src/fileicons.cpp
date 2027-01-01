#include "fileicons.h"

#include "icontile.h"

#include <QImageReader>

using namespace Qt::StringLiterals;

FileIcons::FileIcons()
    : QQuickImageProvider(QQuickImageProvider::Image, QQmlImageProviderBase::ForceAsynchronousImageLoading)
{
}

QImage FileIcons::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const int side = requestedSize.isEmpty() ? 128 : qMax(requestedSize.width(), requestedSize.height());
    const icontile::Request asked = icontile::request(id);
    QImageReader reader(asked.icon);
    // A drawing has no size of its own.
    if (reader.format().startsWith("svg"))
        reader.setScaledSize(reader.size().scaled(side, side, Qt::KeepAspectRatio));
    QImage picture = reader.read();
    if (!picture.isNull()) {
        // As IconProvider: never larger than it is, on a tile of the size.
        if (picture.width() > side || picture.height() > side)
            picture = picture.scaled(side, side, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        picture = icontile::tile(picture, side, asked.shape);
    }
    if (size)
        *size = picture.size();
    return picture;
}

QUrl FileIcons::url(const QString &path)
{
    QUrl url;
    url.setScheme(u"image"_s);
    url.setHost(u"mfruitfile"_s);
    url.setPath(u'/' + path);
    return url;
}
