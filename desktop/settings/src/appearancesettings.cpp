#include "appearancesettings.h"
#include "logging.h"

#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImageReader>
#include <QMap>
#include <QScreen>
#include <QSignalBlocker>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace {

const QString accentId = u"accent"_s;
const QString pictureId = u"picture"_s;

// The drawings installed, by name. The first folder that has one wins.
QList<WallpaperChoice> drawings()
{
    QMap<QString, WallpaperChoice> found;
    const QStringList folders = QStandardPaths::locateAll(QStandardPaths::GenericDataLocation,
                                                          u"backgrounds/mfruitos"_s, QStandardPaths::LocateDirectory);
    for (const QString &folder : folders) {
        const QDir dir(folder);
        for (const QString &light : dir.entryList({u"*-light.*"_s}, QDir::Files)) {
            const QString id = light.section(u"-light."_s, 0, 0);
            const QString dark = id + u"-dark."_s + light.section(u"-light."_s, 1);
            if (id.isEmpty() || found.contains(id) || !dir.exists(dark))
                continue;
            found[id] = {id, id.first(1).toUpper() + id.sliced(1), QUrl::fromLocalFile(dir.filePath(light)),
                         QUrl::fromLocalFile(dir.filePath(dark))};
        }
    }
    return found.values();
}

bool isThere(const QUrl &file)
{
    return file.isLocalFile() && QFileInfo::exists(file.toLocalFile());
}

// The longest side of any screen, in its pixels.
int longestSide()
{
    double longest = 0;
    for (const QScreen *screen : QGuiApplication::screens())
        longest = qMax(longest, qMax(screen->size().width(), screen->size().height()) * screen->devicePixelRatio());
    return longest > 0 ? qCeil(longest) : 1920;
}

} // namespace

int Wallpapers::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_choices.size();
}

QVariant Wallpapers::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};
    const WallpaperChoice &choice = m_choices.at(index.row());
    switch (role) {
    case IdRole:
        return choice.id;
    case Qt::DisplayRole:
    case NameRole:
        return choice.name;
    case LightRole:
        return choice.light;
    case DarkRole:
        return choice.dark;
    case CurrentRole:
        return choice.current;
    }
    return {};
}

QHash<int, QByteArray> Wallpapers::roleNames() const
{
    return {{IdRole, "wallpaper"}, {NameRole, "name"}, {LightRole, "light"}, {DarkRole, "dark"},
            {CurrentRole, "current"}};
}

void Wallpapers::update(const QList<WallpaperChoice> &choices)
{
    const int before = m_choices.size();
    // They keep their order, so those that went go first and new ones come in
    // where they belong.
    for (int i = m_choices.size() - 1; i >= 0; --i) {
        const auto same = [&](const WallpaperChoice &choice) { return choice.id == m_choices.at(i).id; };
        if (std::any_of(choices.begin(), choices.end(), same))
            continue;
        beginRemoveRows({}, i, i);
        m_choices.removeAt(i);
        endRemoveRows();
    }
    for (int i = 0; i < choices.size(); ++i) {
        if (i >= m_choices.size() || m_choices.at(i).id != choices.at(i).id) {
            beginInsertRows({}, i, i);
            m_choices.insert(i, choices.at(i));
            endInsertRows();
        } else if (m_choices.at(i) != choices.at(i)) {
            m_choices[i] = choices.at(i);
            Q_EMIT dataChanged(index(i), index(i));
        }
    }
    if (m_choices.size() != before)
        Q_EMIT countChanged();
}

AppearanceSettings::AppearanceSettings(QObject *parent)
    : QObject(parent)
    , m_wallpapers(new Wallpapers(this))
{
    m_pool.setMaxThreadCount(1);
    connect(&m_look, &DesktopLook::changed, this, [this] {
        refresh();
        Q_EMIT changed();
    });
    refresh();
}

AppearanceSettings::~AppearanceSettings()
{
    // A picture that is being copied is still the person's choice.
    m_pool.waitForDone();
    const QSignalBlocker blocker(this);
    finishPicture();
    DesktopLook::sync();
}

QString AppearanceSettings::summary() const
{
    return !available() ? QString() : dark() ? u"Dark"_s : u"Light"_s;
}

QStringList AppearanceSettings::nameFilters() const
{
    QStringList patterns;
    for (const QByteArray &format : QImageReader::supportedImageFormats()) {
        // Qt's PDF plugin draws the first page: that is no picture.
        if (format == "pdf")
            continue;
        const QString pattern = u"*."_s + QString::fromLatin1(format);
        // Cameras like capitals, and the file chooser tells them apart.
        patterns << pattern << pattern.toUpper();
    }
    return {u"Pictures (%1)"_s.arg(patterns.join(u' '))};
}

QUrl AppearanceSettings::startFolder() const
{
    for (const auto location : {QStandardPaths::PicturesLocation, QStandardPaths::DownloadLocation}) {
        const QString folder = QStandardPaths::writableLocation(location);
        if (QFileInfo(folder).isDir())
            return QUrl::fromLocalFile(folder);
    }
    return QUrl::fromLocalFile(QDir::homePath());
}

QString AppearanceSettings::ownFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/mfruitos/wallpapers"_s;
}

void AppearanceSettings::setDark(bool dark)
{
    qCDebug(lcSettings) << "appearance: choosing" << (dark ? "dark" : "light");
    tell(m_look.setDark(dark));
}

void AppearanceSettings::setAccent(const QString &accent)
{
    qCDebug(lcSettings).noquote() << "appearance: choosing accent" << accent;
    tell(m_look.setAccent(accent));
}

void AppearanceSettings::chooseWallpaper(const QString &id)
{
    for (const WallpaperChoice &choice : m_wallpapers->choices()) {
        if (choice.id != id)
            continue;
        // It is chosen after a picture that is still being copied.
        m_dropped = m_busy;
        qCDebug(lcSettings).noquote() << "appearance: choosing wallpaper" << id;
        tell(m_look.setWallpaper(choice.light, choice.dark));
        return;
    }
}

void AppearanceSettings::choosePicture(const QUrl &picture)
{
    if (m_busy)
        return;
    if (!picture.isLocalFile()) {
        Q_EMIT failed(u"Settings can only use a picture that is on this computer."_s);
        return;
    }
    m_busy = true;
    m_dropped = false;
    Q_EMIT busyChanged();
    m_pool.start([this, file = picture.toLocalFile(), side = longestSide()] {
        m_kept = OwnPicture::keep(file, ownFolder(), side);
        QMetaObject::invokeMethod(this, &AppearanceSettings::finishPicture, Qt::QueuedConnection);
    });
}

void AppearanceSettings::finishPicture()
{
    if (!m_busy)
        return;
    m_busy = false;
    const OwnPicture::Kept kept = std::exchange(m_kept, {});
    if (!kept.file.isEmpty()) {
        const QUrl copy = QUrl::fromLocalFile(kept.file);
        const bool used = !m_dropped && m_look.setWallpaper(copy, copy);
        if (used) {
            qCDebug(lcSettings).noquote() << "appearance: choosing picture" << kept.file;
            OwnPicture::removeOthers(ownFolder(), kept.file);
        } else {
            QFile::remove(kept.file);
        }
        tell(used || m_dropped);
    }
    refresh();
    Q_EMIT busyChanged();
    if (!kept.problem.isEmpty() && !m_dropped)
        Q_EMIT failed(kept.problem);
}

void AppearanceSettings::tell(bool done)
{
    if (done)
        return;
    qCWarning(lcSettings) << "appearance: GNOME's settings did not take it";
    Q_EMIT failed(u"The desktop's settings did not take the change."_s);
}

void AppearanceSettings::refresh()
{
    const QUrl light = lightWallpaper();
    const QUrl dark = darkWallpaper();
    QList<WallpaperChoice> choices{{accentId, u"Accent"_s, {}, {}}};
    choices += drawings();
    int current = -1;
    for (int i = 0; i < choices.size(); ++i) {
        if (choices.at(i).light == light && choices.at(i).dark == dark)
            current = i;
    }
    // Any other picture is the person's, whoever set it. One that has gone
    // shows as the gradient, on the desktop too.
    WallpaperChoice picture{pictureId, u"Your Picture"_s, {}, {}};
    if (current < 0 && (isThere(light) || isThere(dark))) {
        picture.light = light;
        picture.dark = dark;
        picture.current = true;
    } else if (const QStringList copies = OwnPicture::copies(ownFolder()); !copies.isEmpty()) {
        picture.light = picture.dark = QUrl::fromLocalFile(copies.first());
    }
    if (!picture.current)
        choices[qMax(0, current)].current = true;
    if (!picture.light.isEmpty() || !picture.dark.isEmpty())
        choices << picture;
    m_wallpapers->update(choices);
}
