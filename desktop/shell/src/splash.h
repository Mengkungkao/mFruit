// The picture the session shows before the shell draws. labwc is up a second
// or so before the shell; in that second mfruitos-splash.service
// (mfruitos-session) shows a picture of the wallpaper with swaybg, so the
// desktop's background is there at once and the shell's own appears over it
// unseen. The shell keeps that picture (keep(): once its background is drawn,
// and again when Dark Mode changes the wallpaper) and stops the service once
// its own background is up (end()).
#pragma once

#include <QImage>
#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

class Splash : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    explicit Splash(QObject *parent = nullptr);

    // Keeps the picture for the next session, on another thread: a PNG the
    // size of the screen takes a while to make on a Raspberry Pi.
    Q_INVOKABLE void keep(const QImage &picture);
    // Stops mfruitos-splash.service through the systemd user manager. Does
    // nothing when it is not running.
    Q_INVOKABLE void end();

    // Where the picture is kept: $XDG_CACHE_HOME/mfruitos/wallpaper.png, the
    // path mfruitos-splash.service reads (%C/mfruitos/wallpaper.png).
    static QString picturePath();
    // What keep() runs: writes the picture as an opaque PNG, through a
    // temporary file that is synced and renamed, so a power cut leaves the
    // old picture or the new one, never part of one. Nothing is written when
    // the file already has this picture. False if it cannot be written.
    static bool write(const QImage &picture, const QString &path);

    static constexpr const char *unit = "mfruitos-splash.service";
};
