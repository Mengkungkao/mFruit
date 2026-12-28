// For the tests: the catalogue in tests/catalogue, in a folder of the tests'
// own with an icon for VLC, and what dpkg says is installed, in another.
#pragma once

#include <QHash>
#include <QString>

namespace TestCatalogue {

// mFruit Store reads these and not the system's. Call it before anything else.
void isolate();
// The folder they are in, and for a program that a test starts: reads those
// that another process keeps there.
QString path();
void use(const QString &path);
// No apps in the catalogue, or those of tests/catalogue again.
void setEmpty(bool empty);
// Whether the archives' icons are there.
void setIcons(bool there);
// Whether there are apps for Discover: those of tests/discover.json. Not at
// first, and mFruit Store then opens with all apps.
void setDiscover(bool there);
// What is installed from now on, with versions; each has 372 MB.
void setInstalled(const QHash<QString, QString> &packages);
QHash<QString, QString> installed();

} // namespace TestCatalogue
