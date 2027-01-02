#include "picturefolder.h"

#include <QCollator>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QLocale>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace {

// The patterns in "Pictures (*.jpg *.png)".
QStringList patternsOf(const QStringList &nameFilters)
{
    QStringList patterns;
    for (const QString &filter : nameFilters) {
        const qsizetype from = filter.indexOf(u'('), to = filter.lastIndexOf(u')');
        const QString inside = from >= 0 && to > from ? filter.mid(from + 1, to - from - 1) : filter;
        patterns << inside.split(u' ', Qt::SkipEmptyParts);
    }
    return patterns;
}

bool isIn(const QString &path, const QString &folder)
{
    return path == folder || path.startsWith(folder.endsWith(u'/') ? folder : folder + u'/');
}

} // namespace

PictureFolder::PictureFolder(QObject *parent)
    : QObject(parent)
    , m_folder(QDir::homePath())
{
}

void PictureFolder::setNameFilters(const QStringList &nameFilters)
{
    if (nameFilters == m_nameFilters)
        return;
    m_nameFilters = nameFilters;
    m_patterns = patternsOf(nameFilters);
    Q_EMIT nameFiltersChanged();
}

QVariantList PictureFolder::places() const
{
    QVariantList list;
    for (const Place &place : m_places)
        list << QVariantMap{{u"name"_s, place.name}, {u"url"_s, QUrl::fromLocalFile(place.path)}};
    return list;
}

int PictureFolder::place() const
{
    // The innermost: Pictures is in the home folder.
    int found = -1;
    for (int i = 0; i < m_places.size(); ++i) {
        if (isIn(m_folder, m_places.at(i).path)
            && (found < 0 || m_places.at(i).path.size() > m_places.at(found).path.size()))
            found = i;
    }
    return found;
}

void PictureFolder::setFolder(const QUrl &folder)
{
    const QString path = QDir::cleanPath(folder.toLocalFile());
    if (path == m_folder || !QFileInfo(path).isDir())
        return;
    m_folder = path;
    readFolder();
    Q_EMIT changed();
}

QString PictureFolder::nameOf(const QString &path) const
{
    for (const Place &place : m_places) {
        if (place.path == path)
            return place.name;
    }
    return QFileInfo(path).fileName();
}

QString PictureFolder::name() const
{
    return nameOf(m_folder);
}

QString PictureFolder::above() const
{
    const int at = place();
    return at < 0 || m_places.at(at).path == m_folder ? QString() : QFileInfo(m_folder).path();
}

QUrl PictureFolder::up() const
{
    const QString path = above();
    return path.isEmpty() ? QUrl() : QUrl::fromLocalFile(path);
}

QString PictureFolder::upName() const
{
    const QString path = above();
    return path.isEmpty() ? QString() : nameOf(path);
}

void PictureFolder::start(const QUrl &folder)
{
    readPlaces();
    QStringList wanted{QDir::cleanPath(folder.toLocalFile())};
    for (const Place &place : std::as_const(m_places))
        wanted << place.path;
    m_folder = QFileInfo(wanted.first()).isDir() ? wanted.first() : QDir::homePath();
    for (const QString &path : std::as_const(wanted)) {
        if (hasPictures(path)) {
            m_folder = path;
            break;
        }
    }
    readFolder();
    Q_EMIT changed();
}

void PictureFolder::refresh()
{
    readPlaces();
    // Gone meanwhile, with the USB stick it was on.
    if (!QFileInfo(m_folder).isDir())
        m_folder = m_places.isEmpty() ? QDir::homePath() : m_places.first().path;
    readFolder();
    Q_EMIT changed();
}

void PictureFolder::readPlaces()
{
    m_places.clear();
    const auto add = [this](const QString &name, const QString &path) {
        const QString clean = QDir::cleanPath(path);
        if (path.isEmpty() || !QFileInfo(clean).isDir()
            || std::any_of(m_places.cbegin(), m_places.cend(), [&](const Place &place) { return place.path == clean; }))
            return;
        m_places << Place{name, clean};
    };
    // A person without one of these has the home folder in its place: that
    // comes under its own name.
    const auto standard = [&add](const QString &name, QStandardPaths::StandardLocation location) {
        const QString path = QStandardPaths::writableLocation(location);
        if (QDir::cleanPath(path) != QDir::homePath())
            add(name, path);
    };
    standard(u"Pictures"_s, QStandardPaths::PicturesLocation);
    standard(u"Downloads"_s, QStandardPaths::DownloadLocation);
    standard(u"Desktop"_s, QStandardPaths::DesktopLocation);
    add(u"Home"_s, QDir::homePath());
    // Where udisks puts USB sticks and memory cards, by the drive's name.
    const QString person = QFileInfo(QDir::homePath()).fileName();
    const QStringList folders = driveFolders.isEmpty() ? QStringList{u"/media/"_s + person, u"/run/media/"_s + person}
                                                       : driveFolders;
    for (const QString &folder : folders) {
        for (const QFileInfo &drive : QDir(folder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable))
            add(drive.fileName(), drive.filePath());
    }
}

bool PictureFolder::hasPictures(const QString &path) const
{
    return !path.isEmpty() && QDirIterator(path, m_patterns, QDir::Files | QDir::Readable).hasNext();
}

void PictureFolder::readFolder()
{
    m_entries.clear();
    const QDir dir(m_folder);
    const auto add = [this](const QFileInfo &info, bool folder) {
        m_entries << QVariantMap{{u"name"_s, info.fileName()}, {u"url"_s, QUrl::fromLocalFile(info.filePath())},
                                 {u"folder"_s, folder}};
    };
    QFileInfoList folders = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable);
    // The C locale has no order but the bytes'.
    const QLocale language;
    QCollator order(language.language() == QLocale::C ? QLocale(QLocale::English) : language);
    order.setCaseSensitivity(Qt::CaseInsensitive);
    order.setNumericMode(true);
    std::sort(folders.begin(), folders.end(),
              [&order](const QFileInfo &a, const QFileInfo &b) { return order.compare(a.fileName(), b.fileName()) < 0; });
    for (const QFileInfo &folder : std::as_const(folders))
        add(folder, true);
    m_firstPicture = int(m_entries.size());
    for (const QFileInfo &picture : dir.entryInfoList(m_patterns, QDir::Files | QDir::Readable, QDir::Time))
        add(picture, false);
}
