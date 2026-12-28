/* Helpers for the unit tests: folders made for a test and taken away after
 * it, and files written into them. */
#pragma once

#include <glib.h>
#include <glib/gstdio.h>

/* A new empty folder; take it away with remove_tree(). */
static inline char *
make_tmp (void)
{
  g_autoptr (GError) error = NULL;
  char *dir = g_dir_make_tmp ("mfruitos-hardware-test-XXXXXX", &error);
  g_assert_no_error (error);
  return dir;
}

static inline void
remove_tree (const char *path)
{
  if (g_file_test (path, G_FILE_TEST_IS_DIR) && !g_file_test (path, G_FILE_TEST_IS_SYMLINK))
    {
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

/* Writes length bytes (-1: up to the NUL) to folder/name, making the
 * folders. */
static inline void
write_file (const char *folder, const char *name, const char *data, gssize length)
{
  g_autofree char *path = g_build_filename (folder, name, NULL);
  g_autofree char *parent = g_path_get_dirname (path);
  g_assert_cmpint (g_mkdir_with_parents (parent, 0755), ==, 0);
  g_autoptr (GError) error = NULL;
  g_file_set_contents (path, data, length, &error);
  g_assert_no_error (error);
}
