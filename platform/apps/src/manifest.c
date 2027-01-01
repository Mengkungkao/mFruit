#include "manifest.h"

#include <string.h>
#include <unistd.h>

#define LARGEST_MANIFEST (64 * 1024)
#define PATH "^(?!\\.{1,2}(/|$))[A-Za-z0-9._-]+(/(?!\\.{1,2}(/|$))[A-Za-z0-9._-]+)*$"
#define VERSION "^(0|[1-9][0-9]{0,5})(\\.(0|[1-9][0-9]{0,5})){1,2}$"
#define ID "^[A-Za-z][A-Za-z0-9_]*(\\.[A-Za-z][A-Za-z0-9_]*){2,}$"

G_DEFINE_QUARK (mfruit-app-error, app_error)

static const char * const fields[] = {
  "id", "name", "version", "category", "entrypoint", "icon", "permissions", "minimum_os_version",
  "supported_editions", "supported_boards", "network_ports", NULL
};
static const char * const categories[] = {
  "games", "graphics", "internet", "media", "office", "coding", "science", "education", "utilities", "system", NULL
};
static const char * const permissions[] = {
  "network", "bluetooth", "camera", "microphone", "gpio", "usb-serial", "files", NULL
};
static const char * const editions[] = { "desktop", "touch", NULL };

void
app_manifest_free (AppManifest *manifest)
{
  if (manifest == NULL)
    return;
  g_free (manifest->id);
  g_free (manifest->name);
  g_free (manifest->description);
  g_free (manifest->version);
  g_free (manifest->category);
  g_free (manifest->entrypoint);
  g_free (manifest->icon);
  g_strfreev (manifest->permissions);
  g_free (manifest->minimum_os_version);
  g_strfreev (manifest->editions);
  g_strfreev (manifest->boards);
  g_strfreev (manifest->ports);
  g_free (manifest);
}

/* $ alone would also match before a line's end at the end of the text. */
static gboolean
matches (const char *pattern, const char *text)
{
  return g_regex_match_simple (pattern, text, G_REGEX_DOLLAR_ENDONLY, 0);
}

gboolean
app_id_is_valid (const char *id)
{
  return strlen (id) <= 100 && matches (ID, id);
}

static char *
get_text (JsonObject *object, const char *name, glong longest, const char *pattern, GError **error)
{
  JsonNode *node = json_object_get_member (object, name);
  if (json_node_get_value_type (node) != G_TYPE_STRING)
    {
      g_set_error (error, APP_ERROR, 0, "manifest.json: \"%s\" is not a text", name);
      return NULL;
    }
  const char *text = json_node_get_string (node);
  if (!g_utf8_validate (text, -1, NULL) || g_utf8_strlen (text, -1) > longest || !matches (pattern, text))
    {
      g_set_error (error, APP_ERROR, 0, "manifest.json: \"%s\" is not as platform/api/manifest.schema.json asks", name);
      return NULL;
    }
  return g_strdup (text);
}

/* The texts in an array, each one of known (or, without it, like pattern), and
 * none twice. */
static GStrv
get_list (JsonObject *object, const char *name, const char * const *known, const char *pattern, guint fewest,
          GError **error)
{
  JsonNode *node = json_object_get_member (object, name);
  JsonArray *array = JSON_NODE_HOLDS_ARRAY (node) ? json_node_get_array (node) : NULL;
  if (array == NULL || json_array_get_length (array) < fewest)
    {
      g_set_error (error, APP_ERROR, 0, "manifest.json: \"%s\" is not a list%s", name, fewest > 0 ? ", or empty" : "");
      return NULL;
    }
  g_autoptr (GPtrArray) list = g_ptr_array_new_with_free_func (g_free);
  for (guint i = 0; i < json_array_get_length (array); i++)
    {
      JsonNode *item = json_array_get_element (array, i);
      const char *text = json_node_get_value_type (item) == G_TYPE_STRING ? json_node_get_string (item) : NULL;
      if (text == NULL || (known != NULL ? !g_strv_contains (known, text) : strlen (text) > 60 || !matches (pattern, text))
          || g_ptr_array_find_with_equal_func (list, text, g_str_equal, NULL))
        {
          g_set_error (error, APP_ERROR, 0, "manifest.json: \"%s\" has something unknown, or twice: %s", name,
                       text != NULL ? text : "not a text");
          return NULL;
        }
      g_ptr_array_add (list, g_strdup (text));
    }
  g_ptr_array_add (list, NULL);
  return (GStrv) g_ptr_array_free (g_steal_pointer (&list), FALSE);
}

static GStrv
get_ports (JsonObject *object, GError **error)
{
  JsonNode *node = json_object_get_member (object, "network_ports");
  JsonArray *array = JSON_NODE_HOLDS_ARRAY (node) ? json_node_get_array (node) : NULL;
  gboolean good = array != NULL && json_array_get_length (array) <= 32;
  g_autoptr (GPtrArray) list = g_ptr_array_new_with_free_func (g_free);
  for (guint i = 0; good && i < json_array_get_length (array); i++)
    {
      JsonNode *item = json_array_get_element (array, i);
      JsonObject *port = JSON_NODE_HOLDS_OBJECT (item) ? json_node_get_object (item) : NULL;
      good = port != NULL && json_object_get_size (port) == 2 && json_object_has_member (port, "port")
             && json_object_has_member (port, "protocol")
             && json_node_get_value_type (json_object_get_member (port, "port")) == G_TYPE_INT64
             && json_node_get_value_type (json_object_get_member (port, "protocol")) == G_TYPE_STRING;
      if (!good)
        break;
      const gint64 number = json_object_get_int_member (port, "port");
      const char *protocol = json_object_get_string_member (port, "protocol");
      g_autofree char *text = g_strdup_printf ("%" G_GINT64_FORMAT "/%s", number, protocol);
      good = number >= 1024 && number <= 65535 && (g_str_equal (protocol, "tcp") || g_str_equal (protocol, "udp"))
             && !g_ptr_array_find_with_equal_func (list, text, g_str_equal, NULL);
      g_ptr_array_add (list, g_steal_pointer (&text));
    }
  if (!good)
    {
      g_set_error (error, APP_ERROR, 0,
                   "manifest.json: \"network_ports\" is a list of {\"port\": 1024 to 65535, \"protocol\": \"tcp\" or \"udp\"}");
      return NULL;
    }
  g_ptr_array_add (list, NULL);
  return (GStrv) g_ptr_array_free (g_steal_pointer (&list), FALSE);
}

static gboolean
check_fields (JsonObject *object, GError **error)
{
  for (guint i = 0; fields[i] != NULL; i++)
    if (!json_object_has_member (object, fields[i]))
      {
        g_set_error (error, APP_ERROR, 0, "manifest.json has no \"%s\"", fields[i]);
        return FALSE;
      }
  g_autoptr (GList) names = json_object_get_members (object);
  for (GList *name = names; name != NULL; name = name->next)
    if (!g_strv_contains (fields, name->data) && !g_str_equal (name->data, "description"))
      {
        g_set_error (error, APP_ERROR, 0, "manifest.json has \"%s\", which this version of mFruit OS does not know",
                     (const char *) name->data);
        return FALSE;
      }
  return TRUE;
}

AppManifest *
app_manifest_parse (JsonObject *object, GError **error)
{
  g_autoptr (AppManifest) manifest = g_new0 (AppManifest, 1);
  if (!check_fields (object, error)
      || !(manifest->id = get_text (object, "id", 100, ID, error))
      || !(manifest->name = get_text (object, "name", 40, "^[^\\x00-\\x20\\x7f]([^\\x00-\\x1f\\x7f]*[^\\x00-\\x20\\x7f])?$", error))
      || !(manifest->description = json_object_has_member (object, "description")
               ? get_text (object, "description", 160, "^[^\\x00-\\x1f\\x7f]*$", error) : g_strdup (""))
      || !(manifest->version = get_text (object, "version", 40, VERSION, error))
      || !(manifest->category = get_text (object, "category", 40, "^[a-z]+$", error))
      || !(manifest->entrypoint = get_text (object, "entrypoint", 200, PATH, error))
      || !(manifest->icon = get_text (object, "icon", 200, PATH, error))
      || !(manifest->permissions = get_list (object, "permissions", permissions, NULL, 0, error))
      || !(manifest->minimum_os_version = get_text (object, "minimum_os_version", 40, VERSION, error))
      || !(manifest->editions = get_list (object, "supported_editions", editions, NULL, 1, error))
      || !(manifest->boards = get_list (object, "supported_boards", NULL, "^[a-z0-9]+(-[a-z0-9]+)*$", 1, error))
      || !(manifest->ports = get_ports (object, error)))
    return NULL;
  if (!g_strv_contains (categories, manifest->category))
    {
      g_set_error (error, APP_ERROR, 0, "manifest.json: there is no category \"%s\"", manifest->category);
      return NULL;
    }
  if (!g_str_has_suffix (manifest->icon, ".png") && !g_str_has_suffix (manifest->icon, ".svg"))
    {
      g_set_error (error, APP_ERROR, 0, "manifest.json: \"icon\" is not a .png or .svg file");
      return NULL;
    }
  if (manifest->ports[0] != NULL && !g_strv_contains ((const char * const *) manifest->permissions, "network"))
    {
      g_set_error (error, APP_ERROR, 0, "manifest.json has network_ports, but not the permission \"network\"");
      return NULL;
    }
  return g_steal_pointer (&manifest);
}

/* A file in the app; links have been checked to stay in it. */
static gboolean
check_file (const char *folder, const char *name, int access_mode, GError **error)
{
  g_autofree char *path = g_build_filename (folder, name, NULL);
  if (g_file_test (path, G_FILE_TEST_IS_REGULAR) && access (path, access_mode) == 0)
    return TRUE;
  if (g_file_test (path, G_FILE_TEST_IS_REGULAR) && access (path, R_OK) == 0)
    g_set_error (error, APP_ERROR, 0, "%s may not be run. Its author can change that: chmod +x %s", name, name);
  else
    g_set_error (error, APP_ERROR, 0, "manifest.json names %s, which is not a file in the app", name);
  return FALSE;
}

AppManifest *
app_manifest_load (const char *folder, GError **error)
{
  g_autofree char *path = g_build_filename (folder, "manifest.json", NULL);
  g_autoptr (GFile) file = g_file_new_for_path (path);
  g_autoptr (GFileInfo) info = g_file_query_info (file, "standard::type,standard::size", G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS,
                                                  NULL, NULL);
  if (info == NULL || g_file_info_get_file_type (info) != G_FILE_TYPE_REGULAR
      || g_file_info_get_size (info) > LARGEST_MANIFEST)
    {
      g_set_error (error, APP_ERROR, 0, "this is no mFruit OS app: it has no manifest.json at its top, or a huge one");
      return NULL;
    }
  g_autofree char *text = NULL;
  gsize length = 0;
  if (!g_file_get_contents (path, &text, &length, error))
    return NULL;
  g_autoptr (JsonParser) parser = json_parser_new ();
  g_autoptr (GError) wrong = NULL;
  if (!g_utf8_validate_len (text, length, NULL) || !json_parser_load_from_data (parser, text, length, &wrong)
      || json_parser_get_root (parser) == NULL || !JSON_NODE_HOLDS_OBJECT (json_parser_get_root (parser)))
    {
      g_set_error (error, APP_ERROR, 0, "manifest.json is not a JSON object%s%s", wrong != NULL ? ": " : "",
                   wrong != NULL ? wrong->message : "");
      return NULL;
    }
  g_autoptr (AppManifest) manifest = app_manifest_parse (json_node_get_object (json_parser_get_root (parser)), error);
  if (manifest == NULL || !check_file (folder, manifest->entrypoint, R_OK | X_OK, error)
      || !check_file (folder, manifest->icon, R_OK, error))
    return NULL;
  return g_steal_pointer (&manifest);
}

int
app_version_compare (const char *a, const char *b)
{
  g_auto (GStrv) left = g_strsplit (a, ".", 4);
  g_auto (GStrv) right = g_strsplit (b, ".", 4);
  const guint lefts = g_strv_length (left), rights = g_strv_length (right);
  for (guint i = 0; i < 3; i++)
    {
      const guint64 x = i < lefts ? g_ascii_strtoull (left[i], NULL, 10) : 0;
      const guint64 y = i < rights ? g_ascii_strtoull (right[i], NULL, 10) : 0;
      if (x != y)
        return x < y ? -1 : 1;
    }
  return 0;
}

static char *
os_release (const char *root, const char *key)
{
  g_autofree char *path = g_strconcat (root, "/etc/os-release", NULL);
  g_autofree char *text = NULL;
  if (!g_file_get_contents (path, &text, NULL, NULL))
    return NULL;
  g_auto (GStrv) lines = g_strsplit (text, "\n", -1);
  g_autofree char *start = g_strconcat (key, "=", NULL);
  for (guint i = 0; lines[i] != NULL; i++)
    if (g_str_has_prefix (lines[i], start))
      return g_shell_unquote (lines[i] + strlen (start), NULL);
  return NULL;
}

/* Whether the board has the profile of this name (hardware/profiles/). */
static gboolean
is_board (const char *root, const char *name)
{
  g_autofree char *profile = g_strdup_printf ("%s/usr/share/mfruitos/hardware/profiles/%s/board.conf", root, name);
  g_autofree char *path = g_strconcat (root, "/proc/device-tree/compatible", NULL);
  g_autoptr (GKeyFile) keys = g_key_file_new ();
  g_autofree char *names = NULL;
  gsize length = 0;
  if (!g_key_file_load_from_file (keys, profile, G_KEY_FILE_NONE, NULL) || !g_file_get_contents (path, &names, &length, NULL))
    return FALSE;
  g_auto (GStrv) known = g_key_file_get_string_list (keys, "Board", "Compatible", NULL, NULL);
  for (const char *one = names; known != NULL && one < names + length; one += strlen (one) + 1)
    if (g_strv_contains ((const char * const *) known, one))
      return TRUE;
  return FALSE;
}

gboolean
app_manifest_fits (const AppManifest *manifest, const char *root, GError **error)
{
  g_autofree char *id = os_release (root, "ID");
  g_autofree char *version = os_release (root, "VERSION_ID");
  if (g_strcmp0 (id, "mfruitos") != 0 || version == NULL)
    {
      g_set_error (error, APP_ERROR, 0, "this computer does not run mFruit OS");
      return FALSE;
    }
  if (app_version_compare (version, manifest->minimum_os_version) < 0)
    {
      g_set_error (error, APP_ERROR, 0, "%s needs mFruit OS %s or later, and this is %s", manifest->name,
                   manifest->minimum_os_version, version);
      return FALSE;
    }
  /* The desktop edition does not name itself. */
  g_autofree char *variant = os_release (root, "VARIANT_ID");
  const char *edition = variant != NULL ? variant : "desktop";
  if (!g_strv_contains ((const char * const *) manifest->editions, edition))
    {
      g_set_error (error, APP_ERROR, 0, "%s is not for the %s edition of mFruit OS", manifest->name, edition);
      return FALSE;
    }
  for (guint i = 0; manifest->boards[i] != NULL; i++)
    if (is_board (root, manifest->boards[i]))
      return TRUE;
  g_autofree char *boards = g_strjoinv (", ", manifest->boards);
  g_set_error (error, APP_ERROR, 0, "%s is not for this board, only for: %s", manifest->name, boards);
  return FALSE;
}
