#include "settings.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#include <glib/gstdio.h>

static const char *const DEFAULT_DIRS[] = { "/usr/share/mfruitos/settings.d", "/etc/mfruitos/settings.d", NULL };

G_DEFINE_QUARK (core-setting-error-quark, core_setting_error)

GStrv
core_settings_default_dirs (const char * const *envp)
{
  const char *dirs = g_environ_getenv ((char **) envp, "MFRUITOS_SETTINGS_DEFAULTS");
  if (dirs == NULL || *dirs == '\0')
    return g_strdupv ((GStrv) DEFAULT_DIRS);
  g_autoptr (GStrvBuilder) builder = g_strv_builder_new ();
  g_auto (GStrv) parts = g_strsplit (dirs, ":", -1);
  for (char **part = parts; *part != NULL; part++)
    if (**part != '\0')
      g_strv_builder_add (builder, *part);
  return g_strv_builder_end (builder);
}

char *
core_settings_user_file (const char * const *envp)
{
  const char *config = g_environ_getenv ((char **) envp, "XDG_CONFIG_HOME");
  if (config != NULL && g_path_is_absolute (config))
    return g_build_filename (config, "mfruitos", "settings.conf", NULL);
  const char *home = g_environ_getenv ((char **) envp, "HOME");
  if (home == NULL || *home == '\0')
    home = g_get_home_dir ();
  return g_build_filename (home, ".config", "mfruitos", "settings.conf", NULL);
}

static gboolean
word_start (char c)
{
  return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

gboolean
core_settings_check_key (const char *key, GError **error)
{
  gboolean good = strlen (key) <= CORE_SETTINGS_MAX_KEY;
  guint words = 0;
  const char *c = key;
  while (good)
    {
      /* a word: [a-z0-9][a-z0-9-]* */
      if (!word_start (*c))
        {
          good = FALSE;
          break;
        }
      while (word_start (*c) || *c == '-')
        c++;
      words++;
      if (*c == '\0')
        break;
      if (*c != '.')
        good = FALSE;
      c++;
    }
  if (good && words >= 2)
    return TRUE;
  g_set_error (error, CORE_SETTING_ERROR, CORE_SETTING_ERROR_INVALID,
               "'%s' is not a settings key: words of a-z, 0-9 and '-' joined by dots, such as appearance.accent",
               key);
  return FALSE;
}

gboolean
core_settings_check_value (const char *key, GVariant *value, GError **error)
{
  if (strchr (g_variant_get_type_string (value), 'h') != NULL)
    {
      g_set_error (error, CORE_SETTING_ERROR, CORE_SETTING_ERROR_INVALID,
                   "%s: a setting cannot hold a file descriptor", key);
      return FALSE;
    }
  g_autofree char *text = g_variant_print (value, TRUE);
  if (strlen (text) > CORE_SETTINGS_MAX_VALUE)
    {
      g_set_error (error, CORE_SETTING_ERROR, CORE_SETTING_ERROR_INVALID, "%s: the value is larger than %d KiB",
                   key, CORE_SETTINGS_MAX_VALUE / 1024);
      return FALSE;
    }
  return TRUE;
}

gboolean
core_settings_same (GVariant *a, GVariant *b)
{
  return g_str_equal (g_variant_get_type_string (a), g_variant_get_type_string (b)) && g_variant_equal (a, b);
}

static GHashTable *
new_values (void)
{
  return g_hash_table_new_full (g_str_hash, g_str_equal, g_free, (GDestroyNotify) g_variant_unref);
}

/* The settings in a key file, leaving out (with a warning) what is not a
 * key or not a value. */
static GHashTable *
read_values (GKeyFile *keys, const char *where)
{
  GHashTable *values = new_values ();
  g_auto (GStrv) groups = g_key_file_get_groups (keys, NULL);
  for (char **group = groups; *group != NULL; group++)
    {
      g_auto (GStrv) names = g_key_file_get_keys (keys, *group, NULL, NULL);
      for (char **name = names; names != NULL && *name != NULL; name++)
        {
          g_autofree char *key = g_strdup_printf ("%s.%s", *group, *name);
          g_autofree char *text = g_key_file_get_value (keys, *group, *name, NULL);
          g_autoptr (GError) error = NULL;
          g_autoptr (GVariant) value = NULL;
          if (core_settings_check_key (key, &error)
              && (value = g_variant_parse (NULL, text, NULL, NULL, &error)) != NULL
              && core_settings_check_value (key, value, &error))
            g_hash_table_replace (values, g_steal_pointer (&key), g_steal_pointer (&value));
          else
            g_warning ("%s: %s left out: %s", where, key, error->message);
        }
    }
  return values;
}

/* The key file at path; an empty one if there is none. */
static GKeyFile *
load (const char *path, GKeyFileFlags flags)
{
  GKeyFile *keys = g_key_file_new ();
  g_autoptr (GError) error = NULL;
  if (!g_key_file_load_from_file (keys, path, flags, &error))
    {
      if (!g_error_matches (error, G_FILE_ERROR, G_FILE_ERROR_NOENT))
        g_warning ("%s: cannot read it: %s", path, error->message);
      g_key_file_unref (keys);
      keys = g_key_file_new ();
    }
  return keys;
}

static void
merge (GHashTable *into, GHashTable *from)
{
  GHashTableIter iter;
  gpointer key, value;
  g_hash_table_iter_init (&iter, from);
  while (g_hash_table_iter_next (&iter, &key, &value))
    g_hash_table_replace (into, g_strdup (key), g_variant_ref (value));
}

static void
read_files (CoreSettings *settings)
{
  GHashTable *defaults = new_values ();
  for (char **folder = settings->dirs; *folder != NULL; folder++)
    {
      g_autoptr (GDir) dir = g_dir_open (*folder, 0, NULL);
      if (dir == NULL)
        continue;
      g_autoptr (GPtrArray) names = g_ptr_array_new_with_free_func (g_free);
      const char *name;
      while ((name = g_dir_read_name (dir)) != NULL)
        if (g_str_has_suffix (name, ".conf"))
          g_ptr_array_add (names, g_strdup (name));
      g_ptr_array_sort_values (names, (GCompareFunc) strcmp);
      for (guint i = 0; i < names->len; i++)
        {
          g_autofree char *path = g_build_filename (*folder, g_ptr_array_index (names, i), NULL);
          g_autoptr (GKeyFile) keys = load (path, G_KEY_FILE_NONE);
          g_autoptr (GHashTable) values = read_values (keys, path);
          merge (defaults, values);
        }
    }
  g_clear_pointer (&settings->defaults, g_hash_table_unref);
  settings->defaults = defaults;

  g_clear_pointer (&settings->keys, g_key_file_unref);
  settings->keys = load (settings->path, G_KEY_FILE_KEEP_COMMENTS);
  g_autoptr (GHashTable) values = read_values (settings->keys, settings->path);
  GHashTable *user = new_values ();
  GHashTableIter iter;
  gpointer key, value;
  g_hash_table_iter_init (&iter, values);
  while (g_hash_table_iter_next (&iter, &key, &value))
    {
      GVariant *default_value = g_hash_table_lookup (defaults, key);
      if (default_value != NULL && !g_variant_is_of_type (value, g_variant_get_type (default_value)))
        {
          g_warning ("%s: %s left out: its type is %s, the default's %s", settings->path, (char *) key,
                     g_variant_get_type_string (value), g_variant_get_type_string (default_value));
          continue;
        }
      g_hash_table_replace (user, g_strdup (key), g_variant_ref (value));
    }
  g_clear_pointer (&settings->user, g_hash_table_unref);
  settings->user = user;
}

CoreSettings *
core_settings_new (const char *path, const char * const *dirs, CoreSettingsChanged changed, gpointer changed_data)
{
  CoreSettings *settings = g_new0 (CoreSettings, 1);
  settings->path = g_strdup (path);
  settings->dirs = g_strdupv ((GStrv) dirs);
  settings->changed = changed;
  settings->changed_data = changed_data;
  read_files (settings);
  return settings;
}

void
core_settings_free (CoreSettings *settings)
{
  g_free (settings->path);
  g_strfreev (settings->dirs);
  g_clear_pointer (&settings->defaults, g_hash_table_unref);
  g_clear_pointer (&settings->user, g_hash_table_unref);
  g_clear_pointer (&settings->keys, g_key_file_unref);
  g_free (settings);
}

/* Every setting that has a value: the defaults, then the person's. */
static GHashTable *
merged (CoreSettings *settings)
{
  GHashTable *all = new_values ();
  merge (all, settings->defaults);
  merge (all, settings->user);
  return all;
}

static int
compare_strings (const void *a, const void *b)
{
  return strcmp (*(char * const *) a, *(char * const *) b);
}

/* The keys of values, sorted. */
static GStrv
keys_in_order (GHashTable *values)
{
  g_autofree char **keys = (char **) g_hash_table_get_keys_as_array (values, NULL);
  GStrv copy = g_strdupv (keys);
  qsort (copy, g_strv_length (copy), sizeof (char *), compare_strings);
  return copy;
}

GVariant *
core_settings_values (CoreSettings *settings)
{
  g_autoptr (GHashTable) all = merged (settings);
  g_auto (GStrv) keys = keys_in_order (all);
  GVariantBuilder builder;
  g_variant_builder_init (&builder, G_VARIANT_TYPE_VARDICT);
  for (char **key = keys; *key != NULL; key++)
    g_variant_builder_add (&builder, "{sv}", *key, g_hash_table_lookup (all, *key));
  return g_variant_builder_end (&builder);
}

/* Calls changed() with what differs from before. */
static void
announce (CoreSettings *settings, GHashTable *before)
{
  g_autoptr (GHashTable) after = merged (settings);
  g_auto (GStrv) keys = keys_in_order (after);
  GVariantBuilder values;
  g_variant_builder_init (&values, G_VARIANT_TYPE_VARDICT);
  gboolean any = FALSE;
  for (char **key = keys; *key != NULL; key++)
    {
      GVariant *was = g_hash_table_lookup (before, *key);
      GVariant *now = g_hash_table_lookup (after, *key);
      if (was == NULL || !core_settings_same (was, now))
        {
          g_variant_builder_add (&values, "{sv}", *key, now);
          any = TRUE;
        }
    }
  g_auto (GStrv) old = keys_in_order (before);
  g_autoptr (GStrvBuilder) removed_builder = g_strv_builder_new ();
  for (char **key = old; *key != NULL; key++)
    if (!g_hash_table_contains (after, *key))
      {
        g_strv_builder_add (removed_builder, *key);
        any = TRUE;
      }
  g_auto (GStrv) removed = g_strv_builder_end (removed_builder);
  g_autoptr (GVariant) changed = g_variant_ref_sink (g_variant_builder_end (&values));
  if (!any)
    return;
  if (g_log_get_debug_enabled ())
    {
      g_autofree char *text = g_variant_print (changed, FALSE);
      g_autofree char *gone = g_strjoinv (", ", removed);
      g_debug ("settings changed: %s; removed: %s", text, gone);
    }
  if (settings->changed != NULL)
    settings->changed (changed, (const char * const *) removed, settings->changed_data);
}

void
core_settings_reload (CoreSettings *settings)
{
  g_autoptr (GHashTable) before = merged (settings);
  read_files (settings);
  announce (settings, before);
}

GVariant *
core_settings_get (CoreSettings *settings, const char *key, GError **error)
{
  if (!core_settings_check_key (key, error))
    return NULL;
  GVariant *value = g_hash_table_lookup (settings->user, key);
  if (value == NULL)
    value = g_hash_table_lookup (settings->defaults, key);
  if (value == NULL)
    {
      g_set_error (error, CORE_SETTING_ERROR, CORE_SETTING_ERROR_NOT_SET, "%s has no value and no default", key);
      return NULL;
    }
  return g_variant_ref (value);
}

/* Changes a copy of the person's file (sets group.name to text, or takes
 * it away when text is NULL) and writes it whole: to a temporary file,
 * synced, then renamed over the old one. If that fails nothing has
 * changed. */
static gboolean
write_file (CoreSettings *settings, const char *group, const char *name, const char *text, GError **error)
{
  gsize length = 0;
  g_autofree char *data = g_key_file_to_data (settings->keys, &length, NULL);
  g_autoptr (GKeyFile) keys = g_key_file_new ();
  if (length > 0)
    g_key_file_load_from_data (keys, data, length, G_KEY_FILE_KEEP_COMMENTS, NULL);
  if (text != NULL)
    g_key_file_set_value (keys, group, name, text);
  else
    {
      g_key_file_remove_key (keys, group, name, NULL);
      g_auto (GStrv) left = g_key_file_get_keys (keys, group, NULL, NULL);
      if (left != NULL && left[0] == NULL)
        g_key_file_remove_group (keys, group, NULL);
    }
  g_autofree char *out = g_key_file_to_data (keys, &length, NULL);

  g_autofree char *folder = g_path_get_dirname (settings->path);
  g_autoptr (GError) local = NULL;
  if (g_mkdir_with_parents (folder, 0755) != 0)
    g_set_error (&local, G_FILE_ERROR, g_file_error_from_errno (errno), "%s", g_strerror (errno));
  else if (g_file_set_contents_full (settings->path, out, (gssize) length,
                                     G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, 0644, &local))
    {
      /* GLib syncs the file; the rename is only kept once the folder is
       * synced too. */
      int fd = open (folder, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
      if (fd < 0 || fsync (fd) != 0)
        g_set_error (&local, G_FILE_ERROR, g_file_error_from_errno (errno), "%s: %s", folder, g_strerror (errno));
      if (fd >= 0)
        close (fd);
    }
  if (local != NULL)
    {
      g_set_error (error, CORE_SETTING_ERROR, CORE_SETTING_ERROR_FAILED, "cannot write %s: %s", settings->path,
                   local->message);
      return FALSE;
    }
  g_key_file_unref (settings->keys);
  settings->keys = g_steal_pointer (&keys);
  return TRUE;
}

static void
split (const char *key, char **group, char **name)
{
  const char *dot = strrchr (key, '.');
  *group = g_strndup (key, (gsize) (dot - key));
  *name = g_strdup (dot + 1);
}

gboolean
core_settings_set (CoreSettings *settings, const char *key, GVariant *value, GError **error)
{
  g_autoptr (GVariant) owned = g_variant_ref_sink (value);
  if (!core_settings_check_key (key, error) || !core_settings_check_value (key, owned, error))
    return FALSE;
  GVariant *default_value = g_hash_table_lookup (settings->defaults, key);
  if (default_value != NULL && !g_variant_is_of_type (owned, g_variant_get_type (default_value)))
    {
      g_set_error (error, CORE_SETTING_ERROR, CORE_SETTING_ERROR_WRONG_TYPE, "%s takes a value of type %s, not %s",
                   key, g_variant_get_type_string (default_value), g_variant_get_type_string (owned));
      return FALSE;
    }
  GVariant *current = g_hash_table_lookup (settings->user, key);
  if (current != NULL && core_settings_same (current, owned))
    return TRUE;

  g_autoptr (GHashTable) before = merged (settings);
  g_autofree char *group = NULL, *name = NULL;
  split (key, &group, &name);
  g_autofree char *text = g_variant_print (owned, TRUE);
  if (!write_file (settings, group, name, text, error))
    return FALSE;
  g_hash_table_replace (settings->user, g_strdup (key), g_variant_ref (owned));
  announce (settings, before);
  return TRUE;
}

gboolean
core_settings_reset (CoreSettings *settings, const char *key, GError **error)
{
  if (!core_settings_check_key (key, error))
    return FALSE;
  if (!g_hash_table_contains (settings->user, key))
    return TRUE;
  g_autoptr (GHashTable) before = merged (settings);
  g_autofree char *group = NULL, *name = NULL;
  split (key, &group, &name);
  if (!write_file (settings, group, name, NULL, error))
    return FALSE;
  g_hash_table_remove (settings->user, key);
  announce (settings, before);
  return TRUE;
}
