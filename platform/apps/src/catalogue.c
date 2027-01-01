#include "catalogue.h"

#include "files.h"

#include <curl/curl.h>
#include <errno.h>
#include <glib/gstdio.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define KEYRING "/usr/share/keyrings/mfruitos-archive-keyring.pgp"
/* As build/catalogue/catalogue.py has it. */
#define LARGEST_APP (G_GINT64_CONSTANT (500) * 1000 * 1000)
#define LARGEST_CATALOGUE (4 * 1024 * 1024)
#ifdef APP_TESTING
#define PROTOCOLS "http,https"
#else
#define PROTOCOLS "https"
#endif

/* Fetching ------------------------------------------------------------------ */

typedef struct {
  FILE *file;
  GChecksum *checksum;
  gint64 left;
} Fetch;

static size_t
take (char *data, size_t one, size_t size, void *user_data)
{
  Fetch *fetch = user_data;
  if ((gint64) size > fetch->left)
    return CURL_WRITEFUNC_ERROR;
  fetch->left -= size;
  g_checksum_update (fetch->checksum, (const guchar *) data, size);
  return fwrite (data, one, size, fetch->file);
}

/* Returns the SHA-256 of what was written to the file. */
static char *
fetch_to (const char *url, const char *path, gint64 largest, GError **error)
{
  g_autoptr (GChecksum) checksum = g_checksum_new (G_CHECKSUM_SHA256);
  Fetch fetch = { g_fopen (path, "we"), checksum, largest };
  CURL *curl = curl_easy_init ();
  if (fetch.file == NULL || curl == NULL)
    {
      g_set_error (error, APP_ERROR, 0, "cannot write %s", path);
      if (fetch.file != NULL)
        fclose (fetch.file);
      curl_easy_cleanup (curl);
      return NULL;
    }
  char why[CURL_ERROR_SIZE] = "";
  curl_easy_setopt (curl, CURLOPT_URL, url);
  curl_easy_setopt (curl, CURLOPT_PROTOCOLS_STR, PROTOCOLS);
  curl_easy_setopt (curl, CURLOPT_REDIR_PROTOCOLS_STR, PROTOCOLS);
  curl_easy_setopt (curl, CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt (curl, CURLOPT_MAXREDIRS, 10L);
  curl_easy_setopt (curl, CURLOPT_FAILONERROR, 1L);
  curl_easy_setopt (curl, CURLOPT_CONNECTTIMEOUT, 20L);
  /* Given up after half a minute of next to nothing. */
  curl_easy_setopt (curl, CURLOPT_LOW_SPEED_LIMIT, 100L);
  curl_easy_setopt (curl, CURLOPT_LOW_SPEED_TIME, 30L);
  curl_easy_setopt (curl, CURLOPT_ERRORBUFFER, why);
  curl_easy_setopt (curl, CURLOPT_WRITEFUNCTION, take);
  curl_easy_setopt (curl, CURLOPT_WRITEDATA, &fetch);
  const CURLcode result = curl_easy_perform (curl);
  curl_easy_cleanup (curl);
  const gboolean written = fclose (fetch.file) == 0;
  if (result == CURLE_OK && written)
    return g_strdup (g_checksum_get_string (checksum));
  g_set_error (error, APP_ERROR, 0, "cannot fetch %s: %s", url,
               result == CURLE_WRITE_ERROR && fetch.left < CURL_MAX_WRITE_SIZE ? "it is larger than it should be"
               : result == CURLE_OK ? "the disk is full"
               : why[0] != '\0' ? why : curl_easy_strerror (result));
  return NULL;
}

/* The catalogue ------------------------------------------------------------- */

static char *
kept_path (Apps *apps)
{
  g_autofree char *folder = g_path_get_dirname (apps->folder);
  return g_build_filename (folder, "catalogue.json", NULL);
}

static const char *
get_string (JsonObject *object, const char *name)
{
  JsonNode *node = json_object_get_member (object, name);
  return node != NULL && json_node_get_value_type (node) == G_TYPE_STRING ? json_node_get_string (node) : NULL;
}

static gint64
get_int (JsonObject *object, const char *name)
{
  JsonNode *node = json_object_get_member (object, name);
  return node != NULL && json_node_get_value_type (node) == G_TYPE_INT64 ? json_node_get_int (node) : -1;
}

/* made is when it was, which sorts as text. It is the parser's. */
static JsonParser *
read_catalogue (const char *path, const char **made, GError **error)
{
  g_autoptr (JsonParser) parser = json_parser_new ();
  if (!json_parser_load_from_file (parser, path, error))
    return NULL;
  JsonNode *root = json_parser_get_root (parser);
  JsonObject *object = root != NULL && JSON_NODE_HOLDS_OBJECT (root) ? json_node_get_object (root) : NULL;
  if (object != NULL && get_int (object, "format") > 1)
    {
      g_set_error (error, APP_ERROR, 0, "the catalogue is for a newer version of mfruit-app: update mFruit OS");
      return NULL;
    }
  *made = object != NULL ? get_string (object, "made") : NULL;
  if (*made == NULL || get_int (object, "format") != 1
      || !g_regex_match_simple ("^\\d{4}-\\d\\d-\\d\\dT\\d\\d:\\d\\d:\\d\\dZ$", *made, G_REGEX_DOLLAR_ENDONLY, 0)
      || !json_object_has_member (object, "apps") || !JSON_NODE_HOLDS_ARRAY (json_object_get_member (object, "apps")))
    {
      g_set_error (error, APP_ERROR, 0, "the catalogue is damaged");
      return NULL;
    }
  return g_steal_pointer (&parser);
}

/* Writes what was signed, and nothing else that is in the file. */
static gboolean
check_signature (Apps *apps, const char *signed_path, const char *text_path, GError **error)
{
  g_autofree char *keyring = g_strconcat (apps->root, KEYRING, NULL);
  g_autoptr (GError) wrong = NULL;
  g_autoptr (GSubprocess) gpgv =
      g_subprocess_new (G_SUBPROCESS_FLAGS_STDOUT_SILENCE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, &wrong,
                        "gpgv", "--keyring", keyring, "--output", text_path, signed_path, NULL);
  if (gpgv != NULL && g_subprocess_wait_check (gpgv, NULL, &wrong))
    return TRUE;
  g_set_error (error, APP_ERROR, 0, "the catalogue is not signed by mFruit OS (%s)", wrong->message);
  return FALSE;
}

static gboolean
keep_catalogue (Apps *apps, const char *text_path, GError **error)
{
  const char *made, *kept_made;
  g_autoptr (JsonParser) sent = read_catalogue (text_path, &made, error);
  if (sent == NULL)
    return FALSE;
  g_autofree char *kept = kept_path (apps);
  g_autoptr (JsonParser) old = read_catalogue (kept, &kept_made, NULL);
  if (old != NULL && strcmp (made, kept_made) < 0)
    {
      g_set_error (error, APP_ERROR, 0, "the catalogue that was sent is older (%s) than the one that is here (%s)", made,
                   kept_made);
      return FALSE;
    }
  g_autofree char *text = NULL;
  gsize length;
  g_autofree char *folder = g_path_get_dirname (kept);
  g_mkdir_with_parents (folder, 0700);
  return g_file_get_contents (text_path, &text, &length, error) && g_file_set_contents (kept, text, length, error);
}

gboolean
catalogue_refresh (Apps *apps, GError **error)
{
  const char *url = CATALOGUE_URL;
#ifdef APP_TESTING
  url = g_getenv ("MFRUIT_APP_CATALOGUE");
#endif
  g_autofree char *folder = g_dir_make_tmp ("mfruit-app-XXXXXX", error);
  if (folder == NULL)
    return FALSE;
  g_autofree char *signed_path = g_build_filename (folder, "catalogue.json.asc", NULL);
  g_autofree char *text_path = g_build_filename (folder, "catalogue.json", NULL);
  g_autofree char *sha256 = fetch_to (url, signed_path, LARGEST_CATALOGUE, error);
  const gboolean good =
      sha256 != NULL && check_signature (apps, signed_path, text_path, error) && keep_catalogue (apps, text_path, error);
  app_remove (folder, NULL);
  return good;
}

static void
catalogue_app_free (CatalogueApp *app)
{
  app_manifest_free (app->manifest);
  g_free (app->url);
  g_free (app->sha256);
  g_free (app->icon);
  g_free (app);
}

GPtrArray *
catalogue_load (Apps *apps, GError **error)
{
  const char *made;
  g_autofree char *kept = kept_path (apps);
  if (!g_file_test (kept, G_FILE_TEST_EXISTS))
    {
      g_set_error (error, APP_ERROR, 0, "there is no catalogue here yet");
      return NULL;
    }
  g_autoptr (JsonParser) parser = read_catalogue (kept, &made, error);
  if (parser == NULL)
    return NULL;
  g_autoptr (GPtrArray) catalogue = g_ptr_array_new_with_free_func ((GDestroyNotify) catalogue_app_free);
  JsonArray *array = json_object_get_array_member (json_node_get_object (json_parser_get_root (parser)), "apps");
  for (guint i = 0; i < json_array_get_length (array); i++)
    {
      JsonNode *node = json_array_get_element (array, i);
      JsonObject *object = JSON_NODE_HOLDS_OBJECT (node) ? json_node_get_object (node) : NULL;
      JsonNode *manifest_node = object != NULL ? json_object_get_member (object, "manifest") : NULL;
      if (manifest_node == NULL || !JSON_NODE_HOLDS_OBJECT (manifest_node) || get_string (object, "url") == NULL
          || get_string (object, "sha256") == NULL || get_int (object, "size") <= 0)
        continue;
      /* One that asks for what this version does not know is left out, and the
       * others are not. */
      g_autoptr (AppManifest) manifest = app_manifest_parse (json_node_get_object (manifest_node), NULL);
      if (manifest == NULL)
        continue;
      CatalogueApp *app = g_new0 (CatalogueApp, 1);
      app->manifest = g_steal_pointer (&manifest);
      app->url = g_strdup (get_string (object, "url"));
      app->sha256 = g_strdup (get_string (object, "sha256"));
      app->size = get_int (object, "size");
      JsonNode *icon = json_object_get_member (object, "icon");
      app->icon = g_strdup (icon != NULL && JSON_NODE_HOLDS_VALUE (icon) && json_node_get_value_type (icon) == G_TYPE_STRING
                                ? json_node_get_string (icon)
                                : "");
      g_ptr_array_add (catalogue, app);
    }
  return g_steal_pointer (&catalogue);
}

const CatalogueApp *
catalogue_find (GPtrArray *catalogue, const char *id)
{
  for (guint i = 0; i < catalogue->len; i++)
    {
      const CatalogueApp *app = catalogue->pdata[i];
      if (g_str_equal (app->manifest->id, id))
        return app;
    }
  return NULL;
}

char *
catalogue_icon (const CatalogueApp *app)
{
  gsize length = 0;
  g_autofree guchar *picture = g_base64_decode (app->icon, &length);
  if (length == 0)
    return g_strdup ("");
  /* Another picture has another name, which a program that keeps pictures by
   * their names sees. */
  g_autofree char *sum = g_compute_checksum_for_data (G_CHECKSUM_SHA256, picture, length);
  g_autofree char *name = g_strdup_printf ("%s-%.12s%s", app->manifest->id, sum, strrchr (app->manifest->icon, '.'));
  g_autofree char *folder = g_build_filename (g_get_user_cache_dir (), "mfruit-app", "icons", NULL);
  g_autofree char *path = g_build_filename (folder, name, NULL);
  if (g_file_test (path, G_FILE_TEST_EXISTS))
    return g_steal_pointer (&path);
  g_mkdir_with_parents (folder, 0700);
  return g_file_set_contents (path, (const char *) picture, length, NULL) ? g_steal_pointer (&path) : g_strdup ("");
}

/* Fetches what is at an address to a new file, whose path it returns. */
static char *
fetch_to_cache (const char *url, gint64 largest, char **sha256, GError **error)
{
  /* Apps can be large, and /tmp is in memory. */
  g_autofree char *folder = g_build_filename (g_get_user_cache_dir (), "mfruit-app", NULL);
  g_autofree char *path = g_build_filename (folder, "app-XXXXXX", NULL);
  g_mkdir_with_parents (folder, 0700);
  const int fd = g_mkstemp (path);
  if (fd < 0)
    {
      g_set_error (error, APP_ERROR, 0, "cannot write in %s: %s", folder, g_strerror (errno));
      return NULL;
    }
  close (fd);
  *sha256 = fetch_to (url, path, largest, error);
  if (*sha256 != NULL)
    return g_steal_pointer (&path);
  app_remove (path, NULL);
  return NULL;
}

char *
catalogue_download (const CatalogueApp *app, GError **error)
{
  g_autofree char *sha256 = NULL;
  g_autofree char *path = fetch_to_cache (app->url, app->size, &sha256, error);
  if (path == NULL || g_str_equal (sha256, app->sha256))
    return g_steal_pointer (&path);
  g_set_error (error, APP_ERROR, 0, "%s is not the file that the catalogue means", app->url);
  app_remove (path, NULL);
  return NULL;
}

char *
catalogue_look_at (const char *url, GError **error)
{
  char *sha256 = NULL;
  g_autofree char *path = fetch_to_cache (url, LARGEST_APP, &sha256, error);
  if (path != NULL)
    app_remove (path, NULL);
  return sha256;
}

gboolean
catalogue_url_is_valid (const char *url)
{
  for (const char *c = url; *c != '\0'; c++)
    if (*c < '!' || *c > '~')
      return FALSE;
  g_autoptr (GUri) uri = g_uri_parse (url, G_URI_FLAGS_NONE, NULL);
  g_auto (GStrv) schemes = g_strsplit (PROTOCOLS, ",", -1);
  return uri != NULL && g_strv_contains ((const char * const *) schemes, g_uri_get_scheme (uri))
         && g_uri_get_host (uri) != NULL && g_uri_get_host (uri)[0] != '\0' && g_uri_get_userinfo (uri) == NULL;
}
