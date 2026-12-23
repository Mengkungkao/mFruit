#include "splash.h"
#include "logging.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThreadPool>

using namespace Qt::StringLiterals;

Splash::Splash(QObject *parent)
    : QObject(parent)
{
}

QString Splash::picturePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + u"/mfruitos/wallpaper.png"_s;
}

bool Splash::write(const QImage &picture, const QString &path)
{
    if (picture.isNull())
        return false;
    const QImage opaque = picture.convertToFormat(QImage::Format_RGB32);
    const QImage old(path);
    if (!old.isNull() && old.convertToFormat(QImage::Format_RGB32) == opaque)
        return true;
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    // QSaveFile writes to a temporary file, syncs it and renames it over
    // the old one when committed.
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || !opaque.save(&file, "PNG")) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

void Splash::keep(const QImage &picture)
{
    const QString path = picturePath();
    QThreadPool::globalInstance()->start([picture, path] {
        if (write(picture, path))
            qCDebug(lcHome) << "kept the wallpaper's picture for the next session in" << path;
        else
            qCWarning(lcHome) << "cannot keep the wallpaper's picture in" << path;
    });
}

void Splash::end()
{
    QDBusMessage stop = QDBusMessage::createMethodCall(u"org.freedesktop.systemd1"_s, u"/org/freedesktop/systemd1"_s,
                                                       u"org.freedesktop.systemd1.Manager"_s, u"StopUnit"_s);
    stop << QString::fromLatin1(unit) << u"replace"_s;
    // No reply is waited for: an error would only say it was not running.
    QDBusConnection::sessionBus().send(stop);
}
