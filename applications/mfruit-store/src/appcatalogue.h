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
    QString origin;      // "pi-apps" (PiApps), "mfruit" (MFruitApps), or "" for Debian's
    QStringList uses;    // what it says that it uses, in words; mFruit apps only
    QStringList categories; // of AppCatalogue::categories(), such as "games"
    // Its screenshots: the server and the section (PictureSource), or "" for
    // an app without any; and what is on each, or "".
    QString media;
    QString section;
    QStringList captions;

    // What search compares, made by index(): folded words.
    QStringList nameWords;
    QString nameCompact;
    QStringList keywordWords;
    QStringList summaryWords;
    void index();

    bool operator==(const StoreApp &other) const = default;
};

struct StoreCategory
{
    QString id;
    QString name;
    QStringList has; // the desktop entry specification's main categories
};

namespace AppCatalogue {

// The categories that apps are in, in the order that they are shown.
const QList<StoreCategory> &categories();

// By name; empty when there is no catalogue. Making the list takes a second
// on a Pi, and longer after apt got new lists, so it is kept in the person's
// cache and read from there while the catalogue, its icons and the language
// are the same. Not for the main thread; one thread at a time.
QList<StoreApp> read();
// Whether the archives' icons are there too, which apt gets when
// apt-config-icons is installed.
bool hasIcons();

// A description without its markup: paragraphs with an empty line between
// them, and a bullet before each item of a list.
QString text(const QString &markup);

// In the order of their names, as the language has it.
void sort(QList<StoreApp> *apps);

// For tests: whether the last read() took the list that was kept, and where
// that is.
bool wasKept();
QString keptFile();

// For tests: reads this folder's yaml/ and icons/, and not the system's.
void setFolder(const QString &folder);

} // namespace AppCatalogue
