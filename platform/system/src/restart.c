#include "restart.h"

#include <errno.h>
#include <string.h>

#define GROUP "started-with"

struct SystemRestart {
  char *path;
  GHashTable *started;  /* name: the value it started with */
};

SystemRestart *
system_restart_new (const char *path)
{
  SystemRestart *restart = g_new0 (SystemRestart, 1);
  restart->path = g_strdup (path);
  restart->started = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, (GDestroyNotify) g_variant_unref);

  g_autoptr (GKeyFile) file = g_key_file_new ();
  g_autoptr (GError) error = NULL;
  if (!g_key_file_load_from_file (file, path, G_KEY_FILE_NONE, &error))
    {
      if (!g_error_matches (error, G_FILE_ERROR, G_FILE_ERROR_NOENT))
        g_warning ("cannot read %s: %s", path, error->message);
      return restart;
    }
  g_auto (GStrv) names = g_key_file_get_keys (file, GROUP, NULL, NULL);
  for (char **name = names; name != NULL && *name != NULL; name++)
    {
      g_autofree char *text = g_key_file_get_value (file, GROUP, *name, NULL);
      g_autoptr (GError) wrong = NULL;
      GVariant *value = text != NULL ? g_variant_parse (NULL, text, NULL, NULL, &wrong) : NULL;
      if (value != NULL)
        g_hash_table_replace (restart->started, g_strdup (*name), value);
      else
        g_warning ("%s: %s left out: %s", path, *name, wrong != NULL ? wrong->message : "no value");
    }
  return restart;
}

void
system_restart_free (SystemRestart *restart)
{
  g_hash_table_unref (restart->started);
  g_free (restart->path);
  g_free (restart);
}

static void
save (SystemRestart *restart)
{
  g_autoptr (GKeyFile) file = g_key_file_new ();
  g_auto (GStrv) names = system_restart_names (restart);
  for (char **name = names; *name != NULL; name++)
    {
      g_autofree char *text = g_variant_print (g_hash_table_lookup (restart->started, *name), TRUE);
      g_key_file_set_value (file, GROUP, *name, text);
    }
  g_autofree char *folder = g_path_get_dirname (restart->path);
  g_autoptr (GError) error = NULL;
  if (g_mkdir_with_parents (folder, 0755) != 0)
    g_warning ("cannot make %s: %s", folder, g_strerror (errno));
  else if (!g_key_file_save_to_file (file, restart->path, &error))
    g_warning ("cannot keep the settings that need a restart: %s", error->message);
}

gboolean
system_restart_note (SystemRestart *restart, const char *name, GVariant *before, GVariant *after)
{
  GVariant *started = g_hash_table_lookup (restart->started, name);
  if (started == NULL)
    {
      if (g_variant_equal (before, after))
        return FALSE;
      g_hash_table_replace (restart->started, g_strdup (name), g_variant_ref_sink (before));
    }
  else if (g_variant_equal (started, after))
    g_hash_table_remove (restart->started, name);
  else
    return FALSE;
  save (restart);
  return TRUE;
}

gboolean
system_restart_needs (SystemRestart *restart, const char *name)
{
  return g_hash_table_contains (restart->started, name);
}

static int
compare_names (gconstpointer a, gconstpointer b)
{
  return strcmp (*(const char * const *) a, *(const char * const *) b);
}

GStrv
system_restart_names (SystemRestart *restart)
{
  guint n;
  char **names = (char **) g_hash_table_get_keys_as_array (restart->started, &n);
  qsort (names, n, sizeof *names, compare_names);
  /* The array holds the table's keys: copy them. */
  GStrv copy = g_strdupv (names);
  g_free (names);
  return copy;
}
