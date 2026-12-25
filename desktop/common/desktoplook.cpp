// GLib's headers come first, in gnomesettings.h.
#include "gnomesettings.h"

#include "desktoplook.h"

using namespace Qt::StringLiterals;
using namespace GnomeSettings;

namespace {

void onChanged(GSettings *, gchar *, gpointer self)
{
    Q_EMIT static_cast<DesktopLook *>(self)->changed();
}

} // namespace

DesktopLook::DesktopLook(QObject *parent)
    : QObject(parent)
    , m_interface(open("org.gnome.desktop.interface", {"color-scheme", "gtk-theme"}))
    , m_background(open("org.gnome.desktop.background", {"picture-uri", "picture-uri-dark", "picture-options"}))
{
    // A key is announced only once it was read: that is GSettings' way.
    for (const char *key : {"color-scheme", "accent-color", "gtk-theme"}) {
        if (!hasKey(m_interface, key))
            continue;
        getString(m_interface, key);
        g_signal_connect(gsettings(m_interface), (QByteArray("changed::") + key).constData(), G_CALLBACK(onChanged),
                         this);
    }
    for (const char *key : {"picture-uri", "picture-uri-dark", "picture-options"}) {
        if (!m_background)
            break;
        getString(m_background, key);
        g_signal_connect(gsettings(m_background), (QByteArray("changed::") + key).constData(), G_CALLBACK(onChanged),
                         this);
    }
}

DesktopLook::~DesktopLook()
{
    for (void *settings : {m_interface, m_background}) {
        if (!settings)
            continue;
        g_signal_handlers_disconnect_by_data(gsettings(settings), this);
        g_object_unref(gsettings(settings));
    }
}

bool DesktopLook::dark() const
{
    return getString(m_interface, "color-scheme") == u"prefer-dark"_s;
}

QString DesktopLook::accent() const
{
    return getString(m_interface, "accent-color");
}

QUrl DesktopLook::wallpaper(bool dark) const
{
    if (!m_background || getString(m_background, "picture-options") == u"none"_s)
        return {};
    const QUrl url(getString(m_background, dark ? "picture-uri-dark" : "picture-uri"));
    return url.isLocalFile() ? url : QUrl();
}

QString DesktopLook::gtkTheme() const
{
    return getString(m_interface, "gtk-theme");
}

bool DesktopLook::setDark(bool dark)
{
    return setString(m_interface, "color-scheme", dark ? u"prefer-dark"_s : u"default"_s);
}

bool DesktopLook::setAccent(const QString &accent)
{
    return setString(m_interface, "accent-color", accent);
}

bool DesktopLook::setWallpaper(const QUrl &light, const QUrl &dark)
{
    if (!m_background)
        return false;
    // In one go, so that nobody sees the one without the other. A GSettings
    // that delays keeps doing so: this one is for this change alone.
    GSettings *settings = g_settings_new("org.gnome.desktop.background");
    g_settings_delay(settings);
    const auto uri = [](const QUrl &url) { return url.toString(QUrl::FullyEncoded).toUtf8(); };
    bool ok = g_settings_set_string(settings, "picture-uri", uri(light).constData())
              && g_settings_set_string(settings, "picture-uri-dark", uri(dark).constData());
    // Whoever turned pictures off chooses one now.
    if (ok && !light.isEmpty() && getString(m_background, "picture-options") == u"none"_s)
        ok = g_settings_set_string(settings, "picture-options", "zoom");
    if (ok)
        g_settings_apply(settings);
    else
        g_settings_revert(settings);
    g_object_unref(settings);
    return ok;
}

bool DesktopLook::setGtkTheme(const QString &theme)
{
    return setString(m_interface, "gtk-theme", theme);
}

void DesktopLook::sync()
{
    g_settings_sync();
}
