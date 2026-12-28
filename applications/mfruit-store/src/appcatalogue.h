// The apps there are to install: the desktop apps in the catalogue that
// Debian's archives have (AppStream, https://www.freedesktop.org/software/
// appstream/docs/), which apt gets with its lists. It says which package an
// app is in, and what to call and to show of it.
//
// Only the catalogue is read, not the desktop files and metainfo of what is
// installed: everything in mFruit Store can be installed again.
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

struct StoreApp
{
    QString id;          // AppStream's, such as "org.videolan.vlc"
    QString package;
    QString name;
    QString summary;
    QString description; // AppStream's markup; see AppCatalogue::text()
    QString developer;
    QString desktopId;   // what Open starts, such as "vlc.desktop"; or ""
    QString iconName;    // in the icon theme, once it is installed; or ""
    QString iconFile;    // from the archive's own icons; or ""
    QStringList keywords;

    // What search compares, made by index(): folded words.
    QStringList nameWords;
    QString nameCompact;
    QStringList keywordWords;
    QStringList summaryWords;
    void index();
};

namespace AppCatalogue {

// By name; empty when there is no catalogue. It takes a while, longest after
// apt got new lists: not for the main thread. Any thread will do.
QList<StoreApp> read();
// Whether the archives' icons are there too, which apt gets when
// apt-config-icons is installed.
bool hasIcons();

// A description without its markup: paragraphs with an empty line between
// them, and a bullet before each item of a list.
QString text(const QString &markup);

// For tests: reads this folder's yaml/ and icons/, and not the system's.
void setFolder(const QString &folder);

} // namespace AppCatalogue
