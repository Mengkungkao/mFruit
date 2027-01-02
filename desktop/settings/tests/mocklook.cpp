// GLib's headers first: they use "signals" as a name, which Qt's headers make
// a keyword.
#include "gnomesettings.h"

#include "mocklook.h"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>

using namespace Qt::StringLiterals;

namespace {
// Lives as long as the program: the data folders are in it.
QTemporaryDir &dataFolders()
{
    static QTemporaryDir dir;
    return dir;
}

QString drawings()
{
    return dataFolders().path() + u"/share/backgrounds/mfruitos"_s;
}

QString own()
{
    return dataFolders().path() + u"/home/mfruitos/wallpapers"_s;
}

QString pictures()
{
    return dataFolders().path() + u"/Pictures"_s;
}

void write(const QString &file, const QByteArray &text)
{
    QFile out(file);
    if (!out.open(QIODevice::WriteOnly) || out.write(text) != text.size())
        qFatal("cannot write %s", qPrintable(file));
}
} // namespace

void MockLook::isolate(const QString &configHome)
{
    qputenv("GSETTINGS_BACKEND", "memory");
    qputenv("GSETTINGS_SCHEMA_DIR", TEST_SCHEMAS);
    // An on-screen keyboard there is, for the Accessibility page.
    qputenv("MFRUIT_SETTINGS_OSK_AUTOSTART", "/bin/sh");
    qputenv("MFRUIT_SETTINGS_OSK_SQUEEKBOARD", "/bin/sh");
    if (!dataFolders().isValid())
        qFatal("no temporary folder");
    qputenv("XDG_DATA_HOME", (dataFolders().path() + u"/home"_s).toUtf8());
    qputenv("XDG_DATA_DIRS", (dataFolders().path() + u"/share"_s).toUtf8());
    // Nor the folders of whoever runs the tests, in the picture chooser.
    qputenv("HOME", (dataFolders().path() + u"/person"_s).toUtf8());
    QDir().mkpath(QDir::homePath());
    // The person's Pictures folder, as xdg-user-dirs notes it.
    QString config = configHome;
    if (config.isEmpty()) {
        config = dataFolders().path() + u"/config"_s;
        qputenv("XDG_CONFIG_HOME", config.toUtf8());
    }
    QDir().mkpath(config);
    QDir().mkpath(pictures());
    write(config + u"/user-dirs.dirs"_s, "XDG_PICTURES_DIR=\"" + pictures().toUtf8() + "\"\n");
    QDir().mkpath(drawings());
    for (const char *name : {"hills", "citrus"}) {
        for (const auto &[scheme, colour] : {std::pair("light", "#00ff00"), {"dark", "#003300"}}) {
            write(drawings() + u'/' + QLatin1StringView(name) + u'-' + QLatin1StringView(scheme) + u".svg"_s,
                  QByteArray("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"1600\" height=\"1000\">"
                             "<rect width=\"1600\" height=\"1000\" fill=\"")
                      + colour + "\"/></svg>\n");
        }
    }
    // One without its dark half is not offered, nor is anything else there.
    write(drawings() + u"/half-light.svg"_s, "<svg xmlns=\"http://www.w3.org/2000/svg\"/>\n");
    write(drawings() + u"/README"_s, "Drawings.\n");
}

MockLook::MockLook(QObject *parent)
    : QObject(parent)
{
    if (!m_look.available())
        qFatal("the tests' settings are not there");
    QImage photo(400, 300, QImage::Format_RGB32);
    photo.fill(Qt::red);
    if (!photo.save(folder() + u"/photo.png"_s))
        qFatal("cannot write a picture");
    write(folder() + u"/text.png"_s, "No picture.\n");
}

void MockLook::reset()
{
    m_access.setTextScale(1);
    m_access.setPointerSize(24);
    m_access.setHighContrast(false);
    m_access.setReduceMotion(false);
    m_access.setZoomLens(false);
    m_access.setKeyboardAlways(false);
    m_input.restoreDefaults();
    m_input.setLayout({});
    for (const QString &app : m_notifications.apps())
        m_notifications.setShow(app, NotificationChoices::Banners);
    GSettings *gnome = g_settings_new("org.gnome.desktop.notifications");
    g_settings_reset(gnome, "application-children");
    g_object_unref(gnome);
    m_notifications.setDoNotDisturb(false);
    m_notifications.setQuietHours(false);
    m_notifications.setQuietFrom(22 * 60);
    m_notifications.setQuietTo(7 * 60);
    m_notifications.setBannerSeconds(5);
    m_desk.restoreDock();
    m_desk.restoreHome();
    m_desk.setDoubleClick(u"full-screen"_s);
    m_desk.setEdgeSplit(true);
    m_look.setDark(false);
    m_look.setAccent(u"orange"_s);
    m_look.setWallpaper({}, {});
    QDir(own()).removeRecursively();
}

void MockLook::installApp(const QString &id, const QString &name)
{
    const QString folder = dataFolders().path() + u"/home/applications/"_s;
    QDir().mkpath(folder);
    write(folder + id, "[Desktop Entry]\nType=Application\nName=" + name.toUtf8() + "\nExec=true\n");
}

QUrl MockLook::drawing(const QString &file) const
{
    return QUrl::fromLocalFile(drawings() + u'/' + file);
}

QUrl MockLook::picture(const QString &file) const
{
    return QUrl::fromLocalFile(folder() + u'/' + file);
}

void MockLook::makeAlbum() const
{
    const QString last = folder() + u"/garden 14.png"_s;
    if (QFile::exists(last))
        return;
    QDir().mkpath(folder() + u"/Holiday"_s);
    const auto paint = [this](const QString &name, int hue) {
        QImage picture(hue % 2 ? QSize(300, 400) : QSize(400, 300), QImage::Format_RGB32);
        for (int y = 0; y < picture.height(); ++y) {
            for (int x = 0; x < picture.width(); ++x)
                picture.setPixelColor(x, y, QColor::fromHsv((hue + x / 8) % 360, 170, 255 - 130 * y / picture.height()));
        }
        if (!picture.save(folder() + u'/' + name))
            qFatal("cannot write a picture");
    };
    paint(u"Holiday/beach.png"_s, 190);
    paint(u"Holiday/a walk by the river.png"_s, 95);
    for (int i = 1; i <= 14; ++i)
        paint(u"garden %1.png"_s.arg(i), i * 27 % 360);
}

QString MockLook::folder() const
{
    return pictures();
}

QStringList MockLook::copies() const
{
    return QDir(own()).entryList(QDir::Files | QDir::Hidden, QDir::Name);
}
