#include "iconprovider.h"
#include "icontile.h"

#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

IconProvider::IconProvider()
    : QQuickImageProvider(QQuickImageProvider::Pixmap)
{
    setUp();
}

void IconProvider::setUp()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    // The shell and mFruit Store run without a platform theme, so Qt would not
    // know the session's icon theme: name it.
    const QString theme = qEnvironmentVariable("MFRUIT_ICON_THEME", u"mFruit"_s);
    // Where icon themes are: ~/.icons and icons/ in each XDG data folder, as
    // the icon theme specification says. Qt takes them from the platform
    // theme, and not every one gives them (offscreen gives none), so add
    // what is missing.
    QStringList themes = QIcon::themeSearchPaths();
    QStringList wanted{QDir::homePath() + u"/.icons"_s};
    for (const QString &dir : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
        wanted << dir + u"/icons"_s;
    for (const QString &dir : std::as_const(wanted))
        if (!themes.contains(dir))
            themes << dir;
    QIcon::setThemeSearchPaths(themes);
    if (QIcon::themeName() != theme)
        QIcon::setThemeName(theme);
    QIcon::setFallbackThemeName(u"hicolor"_s);
    // Apps that put a picture in /usr/share/pixmaps and name it without a
    // path: QIcon looks there too.
    QStringList paths = QIcon::fallbackSearchPaths();
    for (const QString &dir : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
        paths << dir + u"/pixmaps"_s;
    paths.removeDuplicates();
    QIcon::setFallbackSearchPaths(paths);
}

QIcon IconProvider::icon(const QString &id)
{
    setUp();
    if (QDir::isAbsolutePath(id))
        return QFileInfo(id).isFile() ? QIcon(id) : QIcon();
    if (id.isEmpty())
        return {};
    QIcon icon = QIcon::fromTheme(id);
    // "name.png" in Icon=, which the specification frowns on but apps do.
    if (icon.isNull() && id.contains(u'.'))
        icon = QIcon::fromTheme(QFileInfo(id).completeBaseName());
    return icon;
}

QPixmap IconProvider::requestPixmap(const QString &id, QSize *size, const QSize &requestedSize)
{
    const QSize wanted = requestedSize.isValid() && !requestedSize.isEmpty() ? requestedSize : QSize(128, 128);
    const icontile::Request asked = icontile::request(id);
    const QIcon found = icon(asked.icon);
    if (found.isNull()) {
        if (size)
            *size = QSize();
        return {};
    }
    // The largest the icon has up to the size asked for (QIcon never
    // scales a picture up), made into a tile of that size: full bleed, or
    // on a plate.
    const int side = qMax(wanted.width(), wanted.height());
    const QPixmap pixmap = found.pixmap(QSize(side, side));
    const QPixmap tile = QPixmap::fromImage(icontile::tile(pixmap.toImage(), side, asked.shape));
    if (size)
        *size = tile.size();
    return tile;
}

QUrl IconProvider::url(const QString &id)
{
    QUrl url;
    url.setScheme(u"image"_s);
    url.setHost(u"mfruiticon"_s);
    url.setPath(u'/' + id);
    return url;
}

Icons::Icons(QObject *parent)
    : QObject(parent)
{
}

bool Icons::has(const QString &id) const
{
    return IconProvider::has(id);
}

QUrl Icons::url(const QString &id) const
{
    return has(id) ? IconProvider::url(id) : QUrl();
}
