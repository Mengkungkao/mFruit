// A stand-in for the internet: https://example.org/... is a folder of the
// tests' own, with the pictures of VLC as Debian's server has them. Nothing
// else is there, and nothing is asked of the real one.
#pragma once

#include <QStringList>

namespace TestPictures {

// From now on, and VLC's index, listing and three pictures there: the first is
// broken when that is asked for.
// name is that of their folder: QML asks once for what is at one address.
void add(bool broken = false, const QString &name = QStringLiteral("n3w"));
// The server has nothing.
void takeAway();
// The addresses that were asked for since the last call, after the host.
QStringList asked();

// As Debian's index is: names and folders, compressed.
QByteArray index(const QString &json);
// As its server lists a folder.
QByteArray listing(const QStringList &files);

} // namespace TestPictures
