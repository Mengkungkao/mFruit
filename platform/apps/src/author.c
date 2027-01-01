#include "author.h"

#include "files.h"

#include <errno.h>
#include <glib/gstdio.h>
#include <string.h>
#include <unistd.h>

/* "clock" for org.example.Clock: of a folder and of a file. */
static char *
short_name (const char *id)
{
  return g_ascii_strdown (strrchr (id, '.') + 1, -1);
}

/* A new folder of ours in the cache: apps can be large, and /tmp is in memory. */
static char *
make_work_folder (GError **error)
{
  g_autofree char *cache = g_build_filename (g_get_user_cache_dir (), "mfruit-app", NULL);
  g_autofree char *folder = g_build_filename (cache, "build-XXXXXX", NULL);
  g_mkdir_with_parents (cache, 0700);
  if (g_mkdtemp (folder) != NULL)
    return g_steal_pointer (&folder);
  g_set_error (error, APP_ERROR, 0, "cannot write in %s: %s", cache, g_strerror (errno));
  return NULL;
}

/* Reads a package as install does. */
static AppManifest *
read_package (const char *package, GError **error)
{
  g_autofree char *folder = make_work_folder (error);
  if (folder == NULL)
    return NULL;
  AppManifest *manifest = app_unpack (package, folder, error) ? app_manifest_load (folder, error) : NULL;
  app_remove (folder, NULL);
  return manifest;
}

char *
author_build (Apps *apps, const char *folder, AppManifest **manifest, GError **error)
{
  /* Beside the file that it becomes. It starts with a dot, and so is not
   * packed when that is in the app's own folder. */
  g_autofree char *temporary = g_strdup (".mfruit-app-XXXXXX");
  const int fd = g_mkstemp (temporary);
  if (fd < 0)
    {
      g_set_error (error, APP_ERROR, 0, "cannot write in this folder: %s", g_strerror (errno));
      return NULL;
    }
  close (fd);
  g_autoptr (AppManifest) packed = app_pack (folder, temporary, error) ? read_package (temporary, error) : NULL;
  g_autofree char *package = NULL;
  if (packed != NULL)
    {
      g_autofree char *name = short_name (packed->id);
      package = g_strdup_printf ("%s-%s.mfruitapp", name, packed->version);
      if (g_chmod (temporary, 0644) == 0 && g_rename (temporary, package) == 0)
        {
          *manifest = g_steal_pointer (&packed);
          return g_steal_pointer (&package);
        }
      g_set_error (error, APP_ERROR, 0, "cannot write %s: %s", package, g_strerror (errno));
    }
  g_unlink (temporary);
  return NULL;
}
