// GLib's headers come first: they use "signals" as a name, which Qt's
// headers make a keyword.
#include <gio/gdesktopappinfo.h>

#include "startupapps.h"

#include "logging.h"
#include "notificationapps.h"
#include "searchtext.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>
#include <memory>

using namespace Qt::StringLiterals;

namespace {

constexpr const char *group = G_KEY_FILE_DESKTOP_GROUP;
constexpr const char *hiddenKey = G_KEY_FILE_DESKTOP_KEY_HIDDEN;
constexpr const char *enabledKey = "X-GNOME-Autostart-enabled";
constexpr const char *addedKey = "X-mFruit-Added";
constexpr const char *choiceKey = "X-mFruit-Choice";

struct Free
{
    void operator()(GKeyFile *file) const { g_key_file_free(file); }
    void operator()(GDesktopAppInfo *info) const { g_object_unref(info); }
};
using File = std::unique_ptr<GKeyFile, Free>;
using Info = std::unique_ptr<GDesktopAppInfo, Free>;

File load(const QString &path)
{
    File file(g_key_file_new());
    const auto flags = GKeyFileFlags(G_KEY_FILE_KEEP_COMMENTS | G_KEY_FILE_KEEP_TRANSLATIONS);
    if (path.isEmpty() || !g_key_file_load_from_file(file.get(), QFile::encodeName(path).constData(), flags, nullptr))
        return nullptr;
    return file;
}

bool isTrue(const File &file, const char *key)
{
    return g_key_file_get_boolean(file.get(), group, key, nullptr);
}

// The app of a desktop file, null when its program is not there or it is for
// other desktops.
Info appOf(const File &file)
{
    Info info(file ? g_desktop_app_info_new_from_keyfile(file.get()) : nullptr);
    if (info && !g_desktop_app_info_get_show_in(info.get(), nullptr))
        info.reset();
    return info;
}

// The app that is installed with this ID.
Info installed(const QString &id)
{
    const File file = load(NotificationApps::desktopFile(id));
    return file && !isTrue(file, hiddenKey) ? appOf(file) : nullptr;
}

QVariantMap described(const QString &id, const Info &app)
{
    gchar *icon = g_desktop_app_info_get_string(app.get(), G_KEY_FILE_DESKTOP_KEY_ICON);
    const QVariantMap map{{u"id"_s, id},
                          {u"name"_s, QString::fromUtf8(g_app_info_get_name(G_APP_INFO(app.get())))},
                          {u"icon"_s, QString::fromUtf8(icon)}};
    g_free(icon);
    return map;
}

void sortByName(QVariantList &list)
{
    std::sort(list.begin(), list.end(), [](const QVariant &a, const QVariant &b) {
        const QVariantMap one = a.toMap();
        const QVariantMap two = b.toMap();
        const int order = QString::localeAwareCompare(SearchText::fold(one.value(u"name"_s).toString()),
                                                      SearchText::fold(two.value(u"name"_s).toString()));
        return order != 0 ? order < 0 : one.value(u"id"_s).toString() < two.value(u"id"_s).toString();
    });
}

bool isId(const QString &id)
{
    return !id.contains(u'/') && id.endsWith(u".desktop"_s);
}

} // namespace

StartupApps::StartupApps(QObject *parent)
    : QObject(parent)
    , m_folder(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/autostart"_s)
{
    // A file there changed: wait until it is written.
    m_read.setSingleShot(true);
    m_read.setInterval(200);
    connect(&m_read, &QTimer::timeout, this, &StartupApps::read);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_read, qOverload<>(&QTimer::start));
    read();
}

void StartupApps::watch()
{
    // The shell makes the folder when it starts; adding one does too.
    if (m_watcher.directories().isEmpty() && QFileInfo(m_folder).isDir())
        m_watcher.addPath(m_folder);
}

void StartupApps::read()
{
    watch();
    QVariantList list;
    const QDir folder(m_folder);
    for (const QString &id : folder.entryList({u"*.desktop"_s}, QDir::Files)) {
        const File file = load(folder.filePath(id));
        if (!file)
            continue;
        const bool added = isTrue(file, addedKey);
        const Info app = added ? installed(id) : appOf(file);
        if (!app)
            continue;
        QVariantMap one = described(id, app);
        gchar *enabled = g_key_file_get_string(file.get(), group, enabledKey, nullptr);
        one.insert(u"on"_s, !isTrue(file, hiddenKey) && qstrcmp(enabled, "false") != 0);
        g_free(enabled);
        one.insert(u"added"_s, added);
        list << one;
    }
    sortByName(list);
    if (list == m_list)
        return;
    m_list = list;
    Q_EMIT listChanged();
}

QVariantList StartupApps::matching(const QString &text) const
{
    QSet<QString> seen;
    for (const QVariant &one : m_list)
        seen.insert(one.toMap().value(u"id"_s).toString());
    const QString wanted = SearchText::compact(text);
    QVariantList list;
    for (const QString &folder : NotificationApps::folders()) {
        QDirIterator files(folder, {u"*.desktop"_s}, QDir::Files,
                           QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
        while (files.hasNext()) {
            const QString path = files.next();
            const QString id = QDir(folder).relativeFilePath(path).replace(u'/', u'-');
            // One in an earlier folder wins, also when that one hides it.
            if (seen.contains(id))
                continue;
            seen.insert(id);
            const File file = load(path);
            if (!file || isTrue(file, hiddenKey) || isTrue(file, G_KEY_FILE_DESKTOP_KEY_NO_DISPLAY))
                continue;
            const Info app = appOf(file);
            if (!app)
                continue;
            const QVariantMap one = described(id, app);
            if (SearchText::compact(one.value(u"name"_s).toString()).contains(wanted))
                list << one;
        }
    }
    sortByName(list);
    return list;
}

bool StartupApps::fail(const QString &id, const QString &why)
{
    qCWarning(lcSettings).noquote() << "startup:" << id << "-" << why;
    Q_EMIT failed(tr("The list of startup apps could not be changed."));
    return false;
}

bool StartupApps::add(const QString &id)
{
    const File file = isId(id) && installed(id) ? load(NotificationApps::desktopFile(id)) : nullptr;
    if (!file)
        return fail(id, u"not an app there is"_s);
    if (!QDir().mkpath(m_folder))
        return fail(id, u"cannot make "_s + m_folder);
    g_key_file_set_boolean(file.get(), group, addedKey, true);
    g_key_file_set_string(file.get(), group, choiceKey, "on");
    GError *error = nullptr;
    if (!g_key_file_save_to_file(file.get(), QFile::encodeName(m_folder + u'/' + id).constData(), &error)) {
        const QString why = QString::fromUtf8(error->message);
        g_error_free(error);
        return fail(id, why);
    }
    qCInfo(lcSettings) << "startup:" << id << "opens at login";
    read();
    return true;
}

bool StartupApps::setOn(const QString &id, bool on)
{
    const QString path = m_folder + u'/' + id;
    const File file = isId(id) ? load(path) : nullptr;
    if (!file)
        return fail(id, u"no such file"_s);
    if (on)
        g_key_file_remove_key(file.get(), group, hiddenKey, nullptr);
    else
        g_key_file_set_boolean(file.get(), group, hiddenKey, true);
    g_key_file_remove_key(file.get(), group, enabledKey, nullptr);
    g_key_file_set_string(file.get(), group, choiceKey, on ? "on" : "off");
    GError *error = nullptr;
    // A new file in its place: one that was a link is one no more.
    if (!g_key_file_save_to_file(file.get(), QFile::encodeName(path).constData(), &error)) {
        const QString why = QString::fromUtf8(error->message);
        g_error_free(error);
        return fail(id, why);
    }
    qCInfo(lcSettings) << "startup:" << id << (on ? "on" : "off");
    read();
    return true;
}

bool StartupApps::remove(const QString &id)
{
    if (!isId(id))
        return fail(id, u"not a desktop file's name"_s);
    QFile file(m_folder + u'/' + id);
    if (!file.remove())
        return fail(id, file.errorString());
    qCInfo(lcSettings) << "startup:" << id << "removed";
    read();
    return true;
}
