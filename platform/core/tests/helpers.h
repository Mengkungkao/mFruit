/* Helpers for the unit tests: folders made for a test and taken away after
 * it, files written into them, and string forms of lists for comparing. */
#pragma once

#include <glib.h>
#include <glib/gstdio.h>

#include <string.h>

/* A new empty folder; take it away with remove_tree(). */
static inline char *
make_tmp (void)
{
  g_autoptr (GError) error = NULL;
  char *dir = g_dir_make_tmp ("mfruitos-core-test-XXXXXX", &error);
  g_assert_no_error (error);
  return dir;
}

static inline void
remove_tree (const char *path)
{
  if (g_file_test (path, G_FILE_TEST_IS_DIR) && !g_file_test (path, G_FILE_TEST_IS_SYMLINK))
    {
      g_chmod (path, 0700);
      g_autoptr (GDir) dir = g_dir_open (path, 0, NULL);
      const char *name;
      while (dir != NULL && (name = g_dir_read_name (dir)) != NULL)
        {
          g_autofree char *inner = g_build_filename (path, name, NULL);
          remove_tree (inner);
        }
      g_rmdir (path);
    }
  else
    g_unlink (path);
}

/* Writes text to path, making its folders. */
static inline void
write_file (const char *path, const char *text)
{
  g_autofree char *folder = g_path_get_dirname (path);
  g_assert_cmpint (g_mkdir_with_parents (folder, 0755), ==, 0);
  g_autoptr (GError) error = NULL;
  g_file_set_contents (path, text, -1, &error);
  g_assert_no_error (error);
}

static inline char *
read_file (const char *path)
{
  char *text = NULL;
  g_autoptr (GError) error = NULL;
  g_file_get_contents (path, &text, NULL, &error);
  g_assert_no_error (error);
  return text;
}

/* A desktop file for an app named app_name (NULL: the word before
 * ".desktop", as Mine in org.example.Mine.desktop) that runs true, with
 * body's lines added. */
static inline char *
app_file (const char *folder, const char *name, const char *body, const char *app_name)
{
  g_autofree char *word = NULL;
  if (app_name == NULL)
    {
      g_auto (GStrv) parts = g_strsplit (name, ".", -1);
      guint n = g_strv_length (parts);
      word = g_strdup (parts[n >= 2 ? n - 2 : 0]);
      app_name = word;
    }
  char *path = g_build_filename (folder, name, NULL);
  g_autofree char *text = g_strdup_printf ("[Desktop Entry]\nType=Application\nName=%s\nExec=true\n%s", app_name,
                                           body != NULL ? body : "");
  write_file (path, text);
  return path;
}

/* The words joined by '|'. */
static inline char *
joined (char **words)
{
  return g_strjoinv ("|", words);
}

/* Command lines (a GPtrArray of GStrv) as lines of words joined by '|'. */
static inline char *
lines_of (GPtrArray *commands)
{
  g_autoptr (GString) text = g_string_new (NULL);
  for (guint i = 0; i < commands->len; i++)
    {
      g_autofree char *line = joined (g_ptr_array_index (commands, i));
      g_string_append_printf (text, "%s%s", i > 0 ? "\n" : "", line);
    }
  return g_strdup (text->str);
}

static inline int
compare_strings (const void *a, const void *b)
{
  return strcmp (*(char * const *) a, *(char * const *) b);
}

/* The keys of a hash table with string keys, sorted and joined by '|'. */
static inline char *
keys_of (GHashTable *table)
{
  guint n = 0;
  g_autofree char **keys = (char **) g_hash_table_get_keys_as_array (table, &n);
  qsort (keys, n, sizeof (char *), compare_strings);
  return joined (keys);
}
