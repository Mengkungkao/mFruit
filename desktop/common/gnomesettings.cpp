#include "gnomesettings.h"

namespace GnomeSettings {

namespace {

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

bool set(void *settings, const char *key, GVariant *floating)
{
    GVariant *value = g_variant_ref_sink(floating);
    const bool ok = hasKey(settings, key) && takes(gsettings(settings), key, value)
                    && g_settings_set_value(gsettings(settings), key, value);
    g_variant_unref(value);
    return ok;
}

} // namespace

GSettings *gsettings(void *settings)
{
    return static_cast<GSettings *>(settings);
}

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

bool isChosen(void *settings, const char *key)
{
    if (!hasKey(settings, key))
        return false;
    GVariant *value = g_settings_get_user_value(gsettings(settings), key);
    if (value)
        g_variant_unref(value);
    return value != nullptr;
}

bool setString(void *settings, const char *key, const QString &text)
{
    return set(settings, key, g_variant_new_string(text.toUtf8().constData()));
}

bool getBool(void *settings, const char *key, bool otherwise)
{
    return hasKey(settings, key) ? bool(g_settings_get_boolean(gsettings(settings), key)) : otherwise;
}

int getInt(void *settings, const char *key, int otherwise)
{
    return hasKey(settings, key) ? g_settings_get_int(gsettings(settings), key) : otherwise;
}

uint getUInt(void *settings, const char *key, uint otherwise)
{
    return hasKey(settings, key) ? g_settings_get_uint(gsettings(settings), key) : otherwise;
}

double getDouble(void *settings, const char *key, double otherwise)
{
    return hasKey(settings, key) ? g_settings_get_double(gsettings(settings), key) : otherwise;
}

bool setBool(void *settings, const char *key, bool on)
{
    return set(settings, key, g_variant_new_boolean(on));
}

bool setInt(void *settings, const char *key, int number)
{
    return set(settings, key, g_variant_new_int32(number));
}

bool setUInt(void *settings, const char *key, uint number)
{
    return set(settings, key, g_variant_new_uint32(number));
}

bool setDouble(void *settings, const char *key, double number)
{
    return set(settings, key, g_variant_new_double(number));
}

} // namespace GnomeSettings
