#include "ownpicture.h"

#include <QBuffer>
#include <QColorSpace>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QImageWriter>
#include <QPainter>
#include <QPainterPath>
#include <QSaveFile>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace {

// So that it covers a screen with this longest side, whichever way round.
QSize covering(QSize size, int side, bool larger)
{
    const int shortest = qMin(size.width(), size.height());
    if (shortest <= 0 || (shortest <= side && !larger))
        return size;
    return (QSizeF(size) * side / shortest).toSize().expandedTo({1, 1});
}

QImage read(const QString &source, int side)
{
    QImageReader reader(source);
    // By what is in the file, whatever its name says.
    reader.setDecideFormatFromContent(true);
    reader.setAutoTransform(true);
    // A drawing is as sharp at any size.
    const bool drawing = reader.format().startsWith("svg");
    const QSize size = reader.size();
    // Scaled while it is read, which takes a JPEG far less memory.
    if (size.isValid())
        reader.setScaledSize(covering(size, side, drawing));
    QImage image = reader.read();
    if (!image.isNull() && !size.isValid())
        image = image.scaled(covering(image.size(), side, drawing), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    // The shell takes every picture's colours for sRGB.
    if (image.colorSpace().isValid() && image.colorSpace() != QColorSpace(QColorSpace::SRgb))
        image.convertToColorSpace(QColorSpace::SRgb);
    return image;
}

} // namespace

namespace OwnPicture {

QUrl startFolder()
{
    for (const auto location : {QStandardPaths::PicturesLocation, QStandardPaths::DownloadLocation}) {
        const QString folder = QStandardPaths::writableLocation(location);
        if (QFileInfo(folder).isDir())
            return QUrl::fromLocalFile(folder);
    }
    return QUrl::fromLocalFile(QDir::homePath());
}

Kept keep(const QString &source, const QString &folder, int side)
{
    const QString name = QFileInfo(source).fileName();
    const QImage image = read(source, side);
    if (image.isNull())
        return {{}, u"Settings cannot read “%1”. It may be damaged, or not a picture."_s.arg(name)};

    const bool clear = image.hasAlphaChannel();
    const QString suffix = clear ? u".png"_s : u".jpg"_s;
    qint64 time = QDateTime::currentMSecsSinceEpoch();
    QString file;
    do {
        file = u"%1/picture-%2%3"_s.arg(folder).arg(time++).arg(suffix);
    } while (QFileInfo::exists(file));

    // Whole or not at all, and on the disk before the wallpaper is it.
    QSaveFile out(file);
    bool saved = QDir().mkpath(folder) && out.open(QIODevice::WriteOnly);
    if (saved) {
        QImageWriter writer(&out, clear ? "png" : "jpg");
        if (!clear)
            writer.setQuality(92);
        saved = writer.write(image) && out.commit();
    }
    if (!saved)
        return {{}, u"Settings cannot save a copy of “%1”. The disk may be full."_s.arg(name)};
    return {file, {}};
}

QByteArray round(const QString &source, int side)
{
    const QImage image = read(source, side);
    if (image.isNull())
        return {};
    QImage cut(side, side, QImage::Format_ARGB32_Premultiplied);
    cut.fill(Qt::transparent);
    QPainter painter(&cut);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QPainterPath circle;
    circle.addEllipse(0, 0, side, side);
    painter.setClipPath(circle);
    // A clear picture gets a ground, or it would be a hole.
    painter.fillRect(cut.rect(), Qt::white);
    const int shortest = qMin(image.width(), image.height());
    painter.drawImage(cut.rect(), image, QRect((image.width() - shortest) / 2, (image.height() - shortest) / 2,
                                               shortest, shortest));
    painter.end();
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    return cut.save(&buffer, "png") ? png : QByteArray();
}

QStringList copies(const QString &folder)
{
    QStringList files;
    // Their names say when they were made.
    const QStringList names = QDir(folder).entryList({u"picture-*.jpg"_s, u"picture-*.png"_s}, QDir::Files,
                                                     QDir::Name | QDir::Reversed);
    for (const QString &name : names)
        files << folder + u'/' + name;
    return files;
}

void removeOthers(const QString &folder, const QString &file)
{
    for (const QString &copy : copies(folder)) {
        if (copy != file)
            QFile::remove(copy);
    }
}

} // namespace OwnPicture
