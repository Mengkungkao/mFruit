// The person's own picture for the wallpaper: Settings keeps a copy, so that
// it stays when a USB stick goes, turned upright and no larger than the
// screens need, so that a large photo does not slow a Raspberry Pi.
#pragma once

#include <QString>
#include <QStringList>

namespace OwnPicture {

struct Kept {
    // The copy, or empty with what to tell the person.
    QString file;
    QString problem;
};

// Copies the picture into folder, under a name no copy had before. side is
// the longest side of any screen, in pixels: the copy covers such a screen
// upright and on its side. A smaller picture stays as it is.
Kept keep(const QString &source, const QString &folder, int side);

// The copies in folder, the newest first.
QStringList copies(const QString &folder);

// Removes the copies in folder but for one.
void removeOthers(const QString &folder, const QString &file);

} // namespace OwnPicture
