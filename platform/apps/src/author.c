#include "author.h"

#include "catalogue.h"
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

static char *
template_folder (void)
{
  const char *sdk = NULL;
#ifdef APP_TESTING
  sdk = g_getenv ("MFRUIT_APP_SDK");
#endif
  return g_build_filename (sdk != NULL ? sdk : APP_SDK, "template", NULL);
}

/* Puts value in the place of a text that is in the manifest once. Its other
 * lines stay as the template has them. */
static void
put (GString *text, const char *before, const char *value)
{
  g_autoptr (JsonNode) node = json_node_init_string (json_node_alloc (), value);
  g_autofree char *quoted = json_to_string (node, FALSE);
  g_autofree char *line = g_strdup (before);
  *strrchr (line, '"') = '\0';
  *strrchr (line, '"') = '\0';
  g_autofree char *after = g_strconcat (line, quoted, NULL);
  g_string_replace (text, before, after, 1);
}

static gboolean
fill_in (const char *folder, const char *id, const char *name, GError **error)
{
  g_autofree char *path = g_build_filename (folder, "manifest.json", NULL);
  g_autofree char *template = NULL;
  if (!g_file_get_contents (path, &template, NULL, error))
    return FALSE;
  g_autoptr (GString) text = g_string_new (template);
  put (text, "\"name\": \"App\"", name);
  put (text, "\"id\": \"org.example.App\"", id);
  if (!g_file_set_contents (path, text->str, text->len, error))
    return FALSE;
  g_autoptr (AppManifest) manifest = app_manifest_load (folder, error);
  return manifest != NULL;
}

char *
author_new (const char *id, const char *name, GError **error)
{
  if (!app_id_is_valid (id))
    {
      g_set_error (error, APP_ERROR, 0, "%s is not an ID for an app. It is a domain or an account of yours, backwards, "
                   "and then the app's name: org.example.Clock", id);
      return NULL;
    }
  g_autofree char *folder = short_name (id);
  g_autofree char *template = template_folder ();
  /* An empty folder may be there. */
  if (g_rmdir (folder) != 0 && errno != ENOENT)
    {
      g_set_error (error, APP_ERROR, 0, "there is something called %s here already", folder);
      return NULL;
    }
  if (app_copy (template, folder, error) && fill_in (folder, id, name, error))
    return g_steal_pointer (&folder);
  app_remove (folder, NULL);
  return NULL;
}

void
author_try (Apps *apps, const char *given, char **arguments, GError **error)
{
  g_autofree char *folder = g_canonicalize_filename (given, NULL);
  g_autoptr (AppManifest) manifest = app_manifest_load (folder, error);
  if (manifest == NULL)
    return;
  g_autoptr (GError) unfit = NULL;
  if (!app_manifest_fits (manifest, apps->root, &unfit))
    g_printerr ("mfruit-app: it is not for this computer: %s\n", unfit->message);
  g_autofree char *data = g_build_filename (g_get_user_cache_dir (), "mfruitos", "try", manifest->id, NULL);
  if (g_mkdir_with_parents (data, 0700) == 0)
    apps_start (manifest, folder, data, arguments);
  g_set_error (error, APP_ERROR, 0, "cannot start it");
}

/* The app's file in catalogue/. */
static char *
catalogue_entry (const char *url, const char *sha256)
{
  g_autoptr (JsonBuilder) json = json_builder_new ();
  json_builder_begin_object (json);
  json_builder_set_member_name (json, "url");
  json_builder_add_string_value (json, url);
  json_builder_set_member_name (json, "sha256");
  json_builder_add_string_value (json, sha256);
  json_builder_end_object (json);
  g_autoptr (JsonNode) root = json_builder_get_root (json);
  return json_to_string (root, TRUE);
}

static char *
checksum_of (const char *path, GError **error)
{
  g_autoptr (GMappedFile) file = g_mapped_file_new (path, FALSE, error);
  if (file == NULL)
    return NULL;
  g_autoptr (GBytes) bytes = g_mapped_file_get_bytes (file);
  return g_compute_checksum_for_bytes (G_CHECKSUM_SHA256, bytes);
}

char *
author_publish (Apps *apps, const char *package, const char *url, GError **error)
{
  if (!catalogue_url_is_valid (url))
    {
      g_set_error (error, APP_ERROR, 0, "%s is not an address that starts with https://, without a name or a space in it",
                   url);
      return NULL;
    }
  g_autoptr (AppManifest) manifest = read_package (package, error);
  g_autofree char *sha256 = manifest != NULL ? checksum_of (package, error) : NULL;
  if (sha256 == NULL)
    return NULL;

  /* What no device would take in the place of the one that is there. */
  catalogue_refresh (apps, NULL);
  g_autoptr (GPtrArray) catalogue = catalogue_load (apps, NULL);
  const CatalogueApp *there = catalogue != NULL ? catalogue_find (catalogue, manifest->id) : NULL;
  const int newer = there != NULL ? app_version_compare (manifest->version, there->manifest->version) : 1;
  if (newer <= 0)
    {
      g_set_error (error, APP_ERROR, 0, "version %s of %s is in the catalogue already%s", there->manifest->version,
                   manifest->name, newer == 0 && g_str_equal (sha256, there->sha256) ? ""
                   : ": give this one a higher version in manifest.json, and build it again");
      return NULL;
    }

  g_autofree char *on_the_web = catalogue_look_at (url, error);
  if (on_the_web == NULL)
    return NULL;
  if (!g_str_equal (on_the_web, sha256))
    {
      g_set_error (error, APP_ERROR, 0, "what is at %s is not the same as %s. The address has to be that of the file itself, "
                   "not of a page about it, and the file the one that you built last", url, package);
      return NULL;
    }

  g_autofree char *entry = catalogue_entry (url, sha256);
  if (there != NULL)
    return g_strdup_printf ("Open this page, put the text below in the place of what is there, and send it as a\n"
                            "pull request. GitHub may make a copy (a fork) of the repository for you first.\n\n"
                            "  " CATALOGUE_PAGES "/edit/main/catalogue/%s.json\n\n%s\n", manifest->id, entry);
  g_autofree char *value = g_uri_escape_string (entry, NULL, FALSE);
  return g_strdup_printf ("Open this page: the file is filled in. Send it as a pull request. GitHub may make a\n"
                          "copy (a fork) of the repository for you first.\n\n"
                          "  " CATALOGUE_PAGES "/new/main/catalogue?filename=%s.json&value=%s\n", manifest->id, value);
}
