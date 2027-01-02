// GLib's headers come first: they use "signals" as a name, which Qt's
// headers make a keyword.
#include <gio/gdesktopappinfo.h>

#include "defaultapps.h"

#include "applauncher.h"
#include "logging.h"
#include "notificationapps.h"
#include "searchtext.h"

#include <QFile>

#include <algorithm>
#include <memory>

using namespace Qt::StringLiterals;

namespace {

struct Kind
{
    QString id;
    // The first says which apps there are for it, and which one is in use.
    QList<const char *> types;
};

const QList<Kind> &kinds()
{
    static const QList<Kind> all{
        {u"browser"_s, {"x-scheme-handler/https", "x-scheme-handler/http", "text/html", "application/xhtml+xml"}},
        {u"email"_s, {"x-scheme-handler/mailto"}},
        {u"pictures"_s, {"image/png", "image/jpeg", "image/gif", "image/webp", "image/avif", "image/bmp", "image/tiff",
                         "image/heif", "image/svg+xml"}},
        {u"pdf"_s, {"application/pdf"}},
        {u"music"_s, {"audio/mpeg", "audio/mp4", "audio/aac", "audio/flac", "audio/ogg", "audio/x-vorbis+ogg",
                      "audio/x-opus+ogg", "audio/x-wav", "audio/vnd.wave"}},
        {u"videos"_s, {"video/mp4", "video/x-matroska", "video/webm", "video/quicktime", "video/mpeg", "video/x-msvideo",
                       "video/vnd.avi", "video/ogg"}},
        {u"text"_s, {"text/plain", "text/markdown"}},
        {u"folders"_s, {"inode/directory"}},
    };
    return all;
}

const Kind *kindOf(const QString &id)
{
    const auto it = std::find_if(kinds().begin(), kinds().end(), [&id](const Kind &kind) { return kind.id == id; });
    return it == kinds().end() ? nullptr : &*it;
}

struct Free
{
    void operator()(GAppInfo *app) const { g_object_unref(app); }
    void operator()(GDesktopAppInfo *app) const { g_object_unref(app); }
};
using App = std::unique_ptr<GAppInfo, Free>;

QString idOf(const App &app)
{
    return QString::fromUtf8(g_app_info_get_id(app.get()));
}

// What the menus say of it, or nothing when it is not one to choose.
QVariantMap described(const App &app)
{
    const QString id = app ? idOf(app) : QString();
    if (id.isEmpty() || !G_IS_DESKTOP_APP_INFO(app.get()))
        return {};
    // The menus' file: mFruit OS has other names for some, and hides some.
    const QString path = NotificationApps::desktopFile(id);
    const std::unique_ptr<GDesktopAppInfo, Free> shown(
        path.isEmpty() ? nullptr : g_desktop_app_info_new_from_filename(QFile::encodeName(path).constData()));
    if (!shown || g_desktop_app_info_get_is_hidden(shown.get()) || !g_app_info_should_show(G_APP_INFO(shown.get()))
        || g_desktop_app_info_get_boolean(shown.get(), G_KEY_FILE_DESKTOP_KEY_TERMINAL))
        return {};
    gchar *icon = g_desktop_app_info_get_string(shown.get(), G_KEY_FILE_DESKTOP_KEY_ICON);
    const QVariantMap out{{u"id"_s, id},
                          {u"name"_s, QString::fromUtf8(g_app_info_get_name(G_APP_INFO(shown.get())))},
                          {u"icon"_s, QString::fromUtf8(icon)}};
    g_free(icon);
    return out;
}

QVariantMap inUse(const Kind &kind)
{
    return described(App(g_app_info_get_default_for_type(kind.types.first(), FALSE)));
}

QList<QVariantMap> appsFor(const char *type)
{
    QList<QVariantMap> out;
    GList *all = g_app_info_get_all_for_type(type);
    for (GList *one = all; one; one = one->next) {
        const App app(static_cast<GAppInfo *>(one->data));
        if (const QVariantMap map = described(app); !map.isEmpty())
            out << map;
    }
    g_list_free(all);
    return out;
}

bool has(const QList<QVariantMap> &apps, const QString &id)
{
    return std::any_of(apps.begin(), apps.end(), [&id](const QVariantMap &app) { return app.value(u"id"_s) == id; });
}

} // namespace

DefaultApps::DefaultApps(QObject *parent)
    : QObject(parent)
    , m_monitor(g_app_info_monitor_get())
{
    // It tells of each file.
    m_read.setSingleShot(true);
    m_read.setInterval(200);
    connect(&m_read, &QTimer::timeout, this, &DefaultApps::read);
    m_changed = g_signal_connect_swapped(m_monitor, "changed", G_CALLBACK(+[](DefaultApps *self) { self->m_read.start(); }),
                                         this);
    read();
}

DefaultApps::~DefaultApps()
{
    g_signal_handler_disconnect(m_monitor, m_changed);
    g_object_unref(m_monitor);
}

void DefaultApps::read()
{
    QVariantMap apps;
    for (const Kind &kind : kinds())
        apps.insert(kind.id, inUse(kind));
    if (apps == m_apps)
        return;
    m_apps = apps;
    Q_EMIT appsChanged();
}

QVariantList DefaultApps::choices(const QString &id) const
{
    const Kind *kind = kindOf(id);
    if (!kind)
        return {};
    QList<QVariantMap> apps = appsFor(kind->types.first());
    const QVariantMap current = inUse(*kind);
    if (!current.isEmpty() && !has(apps, current.value(u"id"_s).toString()))
        apps << current;
    std::sort(apps.begin(), apps.end(), [](const QVariantMap &a, const QVariantMap &b) {
        return QString::localeAwareCompare(SearchText::fold(a.value(u"name"_s).toString()),
                                           SearchText::fold(b.value(u"name"_s).toString())) < 0;
    });
    QVariantList out;
    for (QVariantMap app : std::as_const(apps)) {
        app.insert(u"current"_s, app.value(u"id"_s) == current.value(u"id"_s));
        out << app;
    }
    return out;
}

bool DefaultApps::choose(const QString &id, const QString &appId)
{
    const auto fail = [&](const QString &why) {
        qCWarning(lcSettings).noquote() << "default apps:" << id << "-" << appId << "-" << why;
        Q_EMIT failed(tr("The app could not be chosen."));
        return false;
    };
    const Kind *kind = kindOf(id);
    if (!kind || !has(appsFor(kind->types.first()), appId))
        return fail(u"not an app for it"_s);
    const std::unique_ptr<GDesktopAppInfo, Free> app(g_desktop_app_info_new(appId.toUtf8().constData()));
    if (!app)
        return fail(u"it is gone"_s);
    for (const char *type : kind->types) {
        if (!has(appsFor(type), appId))
            continue;
        GError *error = nullptr;
        if (!g_app_info_set_as_default_for_type(G_APP_INFO(app.get()), type, &error)) {
            const QString why = QString::fromUtf8(error->message);
            g_error_free(error);
            read();
            return fail(why);
        }
    }
    qCInfo(lcSettings) << "default apps:" << id << "opens in" << appId;
    read();
    return true;
}

void DefaultApps::openStore()
{
    AppLauncher::launch(this, u"org.mfruitos.Store.desktop"_s, {},
                        [this](const QString &problem) { Q_EMIT failed(problem); });
}
