/* The person's mFruit OS settings: keys and values, with defaults.
 *
 * A key is two or more words of lower-case letters, digits and dashes
 * joined by dots ("appearance.accent"); in the files the words before the
 * last are the group and the last is the key:
 *
 *     [appearance]
 *     accent='blue'
 *
 * A value is a GVariant, written as GVariant text with type annotations
 * where the text alone would not say the type (so "uint32 5", but "5" for
 * an int32), and read back as the same type.
 *
 * Defaults come from *.conf files in the default folders, a later file and
 * a later folder winning: /usr/share/mfruitos/settings.d (packages), then
 * /etc/mfruitos/settings.d (the administrator). The person's values are in
 * $XDG_CONFIG_HOME/mfruitos/settings.conf. A setting with a default keeps
 * the default's type.
 */
#pragma once

#include <glib.h>

G_BEGIN_DECLS

#define CORE_SETTING_ERROR (core_setting_error_quark ())
GQuark core_setting_error_quark (void);

typedef enum {
  CORE_SETTING_ERROR_INVALID,     /* not a key, or not a value a setting can hold */
  CORE_SETTING_ERROR_NOT_SET,     /* no value and no default */
  CORE_SETTING_ERROR_WRONG_TYPE,  /* not the default's type */
  CORE_SETTING_ERROR_FAILED,      /* the file cannot be written */
} CoreSettingError;

#define CORE_SETTINGS_MAX_KEY 255
#define CORE_SETTINGS_MAX_VALUE (64 * 1024)

/* The default folders, from $MFRUITOS_SETTINGS_DEFAULTS (folders separated
 * by ':') or the two above. */
GStrv core_settings_default_dirs (const char * const *envp);
/* The person's file. */
char *core_settings_user_file (const char * const *envp);

gboolean core_settings_check_key (const char *key, GError **error);
gboolean core_settings_check_value (const char *key, GVariant *value, GError **error);
gboolean core_settings_same (GVariant *a, GVariant *b);

/* Called with what changed, after every change however it came: values
 * (a{sv}) and the keys that no longer have a value. */
typedef void (*CoreSettingsChanged) (GVariant *values, const char * const *removed, gpointer user_data);

typedef struct {
  char *path;
  GStrv dirs;
  GHashTable *defaults;  /* key -> GVariant */
  GHashTable *user;      /* key -> GVariant */
  GKeyFile *keys;        /* the person's file, as read or last written */
  CoreSettingsChanged changed;
  gpointer changed_data;
} CoreSettings;

CoreSettings *core_settings_new (const char *path, const char * const *dirs, CoreSettingsChanged changed,
                                 gpointer changed_data);
void core_settings_free (CoreSettings *settings);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (CoreSettings, core_settings_free)

/* Every setting that has a value, as a{sv} by key. */
GVariant *core_settings_values (CoreSettings *settings);
/* Reads the files again, after a change on disk. */
void core_settings_reload (CoreSettings *settings);
/* The value of a key (a new reference), or NULL with error. */
GVariant *core_settings_get (CoreSettings *settings, const char *key, GError **error);
gboolean core_settings_set (CoreSettings *settings, const char *key, GVariant *value, GError **error);
gboolean core_settings_reset (CoreSettings *settings, const char *key, GError **error);

G_END_DECLS
