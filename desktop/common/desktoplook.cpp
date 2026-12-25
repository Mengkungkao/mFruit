// GLib's headers first: they use "signals" as a name, which Qt's headers make
// a keyword.
#include <gio/gio.h>

#include "desktoplook.h"

using namespace Qt::StringLiterals;

namespace {

GSettings *gsettings(void *settings)
{
    return static_cast<GSettings *>(settings);
}

// The settings of a schema, or null: GSettings ends the program over a schema
// or a key it does not have, so look first.
GSettings *open(const char *schemaId, std::initializer_list<const char *> keys)
{
    GSettingsSchemaSource *source = g_settings_schema_source_get_default();
    GSettingsSchema *schema = source ? g_settings_schema_source_lookup(source, schemaId, TRUE) : nullptr;
    if (!schema)
        return nullptr;
    bool usable = true;
    for (const char *key : keys)
        usable = usable && g_settings_schema_has_key(schema, key);
    g_settings_schema_unref(schema);
    return usable ? g_settings_new(schemaId) : nullptr;
}

bool hasKey(void *settings, const char *key)
{
    if (!settings)
        return false;
    GSettingsSchema *schema = nullptr;
    g_object_get(gsettings(settings), "settings-schema", &schema, nullptr);
    const bool has = schema && g_settings_schema_has_key(schema, key);
    if (schema)
        g_settings_schema_unref(schema);
    return has;
}

QString getString(void *settings, const char *key)
{
    if (!hasKey(settings, key))
        return {};
    gchar *value = g_settings_get_string(gsettings(settings), key);
    const QString out = QString::fromUtf8(value);
    g_free(value);
    return out;
}

// Whether the key takes this value: GSettings only warns about one that is
// not among a key's choices.
bool takes(GSettings *settings, const char *key, GVariant *value)
{
    GSettingsSchema *schema = nullptr;
    g_object_get(settings, "settings-schema", &schema, nullptr);
    GSettingsSchemaKey *schemaKey = g_settings_schema_get_key(schema, key);
    const bool ok = g_settings_schema_key_range_check(schemaKey, value);
    g_settings_schema_key_unref(schemaKey);
    g_settings_schema_unref(schema);
    return ok;
}

bool setString(void *settings, const char *key, const QString &text)
{
    if (!hasKey(settings, key))
        return false;
    GVariant *value = g_variant_ref_sink(g_variant_new_string(text.toUtf8().constData()));
    const bool ok = takes(gsettings(settings), key, value) && g_settings_set_value(gsettings(settings), key, value);
    g_variant_unref(value);
    return ok;
}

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
