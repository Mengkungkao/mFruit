#include "desktop.h"

#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define GROUP "Desktop Entry"

G_DEFINE_QUARK (core-desktop-error-quark, core_desktop_error)

/* Entries ------------------------------------------------------------------- */

static void
entry_clear (CoreDesktopEntry *entry)
{
  g_free (entry->id);
  g_free (entry->path);
  g_free (entry->name);
  g_free (entry->generic_name);
  g_free (entry->comment);
  g_free (entry->icon);
  g_free (entry->exec);
  g_free (entry->try_exec);
  g_free (entry->working_directory);
  g_free (entry->startup_wm_class);
  g_strfreev (entry->keywords);
  g_strfreev (entry->categories);
  g_strfreev (entry->only_show_in);
  g_strfreev (entry->not_show_in);
}

static GStrv
empty_strv (void)
{
  return g_new0 (char *, 1);
}

CoreDesktopEntry *
core_desktop_entry_new (const char *id, const char *path)
{
  CoreDesktopEntry *entry = g_atomic_rc_box_new0 (CoreDesktopEntry);
  entry->id = g_strdup (id);
  entry->path = g_strdup (path);
  entry->name = g_strdup ("");
  entry->generic_name = g_strdup ("");
  entry->comment = g_strdup ("");
  entry->icon = g_strdup ("");
  entry->exec = g_strdup ("");
  entry->try_exec = g_strdup ("");
  entry->working_directory = g_strdup ("");
  entry->startup_wm_class = g_strdup ("");
  entry->keywords = empty_strv ();
  entry->categories = empty_strv ();
  entry->only_show_in = empty_strv ();
  entry->not_show_in = empty_strv ();
  return entry;
}

CoreDesktopEntry *
core_desktop_entry_ref (CoreDesktopEntry *entry)
{
  return g_atomic_rc_box_acquire (entry);
}

void
core_desktop_entry_unref (CoreDesktopEntry *entry)
{
  g_atomic_rc_box_release_full (entry, (GDestroyNotify) entry_clear);
}

char *
core_without_suffix (const char *app_id)
{
  if (g_str_has_suffix (app_id, CORE_DESKTOP_SUFFIX))
    return g_strndup (app_id, strlen (app_id) - strlen (CORE_DESKTOP_SUFFIX));
  return g_strdup (app_id);
}

char *
core_with_suffix (const char *app_id)
{
  if (g_str_has_suffix (app_id, CORE_DESKTOP_SUFFIX))
    return g_strdup (app_id);
  return g_strconcat (app_id, CORE_DESKTOP_SUFFIX, NULL);
}

/* Reading ------------------------------------------------------------------- */

static void
add_once (GPtrArray *dirs, char *dir)
{
  for (guint i = 0; i < dirs->len; i++)
    if (g_str_equal (g_ptr_array_index (dirs, i), dir))
      {
        g_free (dir);
        return;
      }
  g_ptr_array_add (dirs, dir);
}

GStrv
core_application_dirs (const char * const *envp)
{
  const char *home = g_environ_getenv ((char **) envp, "HOME");
  if (home == NULL || *home == '\0')
    home = g_get_home_dir ();

  const char *data_home_env = g_environ_getenv ((char **) envp, "XDG_DATA_HOME");
  g_autofree char *data_home = NULL;
  if (data_home_env != NULL && g_path_is_absolute (data_home_env))
    data_home = g_strdup (data_home_env);
  else
    data_home = g_build_filename (home, ".local", "share", NULL);

  const char *os = g_environ_getenv ((char **) envp, "MFRUIT_OS_APPLICATIONS");
  if (os == NULL || *os == '\0')
    os = CORE_OS_APPLICATIONS;

  const char *data_dirs = g_environ_getenv ((char **) envp, "XDG_DATA_DIRS");
  if (data_dirs == NULL || *data_dirs == '\0')
    data_dirs = "/usr/local/share:/usr/share";

  GPtrArray *dirs = g_ptr_array_new ();
  add_once (dirs, g_build_filename (data_home, "applications", NULL));
  add_once (dirs, g_strdup (os));
  g_auto (GStrv) parts = g_strsplit (data_dirs, ":", -1);
  for (char **part = parts; *part != NULL; part++)
    if (g_path_is_absolute (*part))
      add_once (dirs, g_build_filename (*part, "applications", NULL));
  g_ptr_array_add (dirs, NULL);
  return (GStrv) g_ptr_array_free (dirs, FALSE);
}

char *
core_unescape (const char *value)
{
  GString *out = g_string_sized_new (strlen (value));
  for (const char *c = value; *c != '\0'; c++)
    {
      if (*c != '\\' || c[1] == '\0')
        {
          g_string_append_c (out, *c);
          continue;
        }
      c++;
      switch (*c)
        {
        case 's': g_string_append_c (out, ' '); break;
        case 'n': g_string_append_c (out, '\n'); break;
        case 't': g_string_append_c (out, '\t'); break;
        case 'r': g_string_append_c (out, '\r'); break;
        case '\\': g_string_append_c (out, '\\'); break;
        default:
          g_string_append_c (out, '\\');
          g_string_append_c (out, *c);
        }
    }
  return g_string_free (out, FALSE);
}

static void
add_item (GPtrArray *items, GString *item)
{
  char *text = core_unescape (item->str);
  if (*text != '\0')
    g_ptr_array_add (items, text);
  else
    g_free (text);
  g_string_truncate (item, 0);
}

GStrv
core_split_list (const char *value)
{
  GPtrArray *items = g_ptr_array_new ();
  g_autoptr (GString) item = g_string_new (NULL);
  for (const char *c = value; *c != '\0'; c++)
    {
      if (*c == '\\' && c[1] == ';')
        {
          g_string_append_c (item, ';');
          c++;
        }
      else if (*c == ';')
        add_item (items, item);
      else
        g_string_append_c (item, *c);
    }
  if (item->len > 0)
    add_item (items, item);
  g_ptr_array_add (items, NULL);
  return (GStrv) g_ptr_array_free (items, FALSE);
}

static char *
raw (GKeyFile *keys, const char *key)
{
  return g_key_file_get_value (keys, GROUP, key, NULL);
}

static char *
text (GKeyFile *keys, const char *key)
{
  g_autofree char *value = raw (keys, key);
  return value == NULL ? g_strdup ("") : core_unescape (value);
}

/* The value for the first of the languages that has one, as it is in the
 * file. */
static char *
localized (GKeyFile *keys, const char *key, const char * const *languages)
{
  for (const char * const *language = languages; *language != NULL; language++)
    {
      if (g_str_equal (*language, "C"))
        break;
      g_autofree char *name = g_strdup_printf ("%s[%s]", key, *language);
      char *value = raw (keys, name);
      if (value != NULL)
        return value;
    }
  char *value = raw (keys, key);
  return value == NULL ? g_strdup ("") : value;
}

static char *
localized_text (GKeyFile *keys, const char *key, const char * const *languages)
{
  g_autofree char *value = localized (keys, key, languages);
  return core_unescape (value);
}

static GStrv
list (GKeyFile *keys, const char *key)
{
  g_autofree char *value = raw (keys, key);
  return core_split_list (value == NULL ? "" : value);
}

static gboolean
is_true (GKeyFile *keys, const char *key)
{
  g_autofree char *value = raw (keys, key);
  return g_strcmp0 (value, "true") == 0;
}

static void
replace (char **field, char *value)
{
  g_free (*field);
  *field = value;
}

static void
replace_strv (GStrv *field, GStrv value)
{
  g_strfreev (*field);
  *field = value;
}

CoreDesktopEntry *
core_read_entry (const char *path, const char *app_id, const char * const *languages, GError **error)
{
  g_autoptr (GKeyFile) keys = g_key_file_new ();
  /* GKeyFile keeps only the translations for GLib's languages unless told
   * to keep them all. */
  if (!g_key_file_load_from_file (keys, path, languages != NULL ? G_KEY_FILE_KEEP_TRANSLATIONS : G_KEY_FILE_NONE,
                                  error))
    return NULL;
  CoreDesktopEntry *entry = core_desktop_entry_new (app_id, path);
  if (!g_key_file_has_group (keys, GROUP))
    return entry;
  if (languages == NULL)
    languages = g_get_language_names ();

  g_autofree char *type = text (keys, "Type");
  entry->application = g_str_equal (type, "Application");
  replace (&entry->name, localized_text (keys, "Name", languages));
  replace (&entry->generic_name, localized_text (keys, "GenericName", languages));
  replace (&entry->comment, localized_text (keys, "Comment", languages));
  g_autofree char *keywords = localized (keys, "Keywords", languages);
  replace_strv (&entry->keywords, core_split_list (keywords));
  replace (&entry->icon, text (keys, "Icon"));
  replace (&entry->exec, text (keys, "Exec"));
  replace (&entry->try_exec, text (keys, "TryExec"));
  replace (&entry->working_directory, text (keys, "Path"));
  replace (&entry->startup_wm_class, text (keys, "StartupWMClass"));
  replace_strv (&entry->categories, list (keys, "Categories"));
  replace_strv (&entry->only_show_in, list (keys, "OnlyShowIn"));
  replace_strv (&entry->not_show_in, list (keys, "NotShowIn"));
  entry->terminal = is_true (keys, "Terminal");
  entry->no_display = is_true (keys, "NoDisplay");
  entry->hidden = is_true (keys, "Hidden");
  return entry;
}

/* The names in a folder, sorted; NULL if it cannot be read. */
static GPtrArray *
sorted_names (const char *folder)
{
  g_autoptr (GDir) dir = g_dir_open (folder, 0, NULL);
  if (dir == NULL)
    return NULL;
  GPtrArray *names = g_ptr_array_new_with_free_func (g_free);
  const char *name;
  while ((name = g_dir_read_name (dir)) != NULL)
    g_ptr_array_add (names, g_strdup (name));
  g_ptr_array_sort_values (names, (GCompareFunc) strcmp);
  return names;
}

/* Whether a folder has been seen before: a link can lead back up. */
static gboolean
seen_before (GHashTable *seen, const char *folder)
{
  struct stat st;
  if (stat (folder, &st) != 0 || !S_ISDIR (st.st_mode))
    return TRUE;
  char *key = g_strdup_printf ("%ju:%ju", (uintmax_t) st.st_dev, (uintmax_t) st.st_ino);
  if (g_hash_table_contains (seen, key))
    {
      g_free (key);
      return TRUE;
    }
  g_hash_table_add (seen, key);
  return FALSE;
}

/* Reads the desktop files in folder, then in the folders in it, each in
 * order of name; prefix is the ID's start for the files in it. */
static void
walk (GHashTable *entries, const char *folder, const char *prefix, GHashTable *seen)
{
  if (seen_before (seen, folder))
    return;
  g_autoptr (GPtrArray) names = sorted_names (folder);
  if (names == NULL)
    return;
  g_autoptr (GPtrArray) subfolders = g_ptr_array_new_with_free_func (g_free);
  for (guint i = 0; i < names->len; i++)
    {
      const char *name = g_ptr_array_index (names, i);
      g_autofree char *path = g_build_filename (folder, name, NULL);
      if (g_file_test (path, G_FILE_TEST_IS_DIR))
        {
          g_ptr_array_add (subfolders, g_strdup (name));
          continue;
        }
      if (!g_str_has_suffix (name, CORE_DESKTOP_SUFFIX))
        continue;
      g_autofree char *id = prefix == NULL ? g_strdup (name) : g_strconcat (prefix, "-", name, NULL);
      if (g_hash_table_contains (entries, id))
        continue;  /* a folder earlier in the list has it */
      CoreDesktopEntry *entry = core_read_entry (path, id, NULL, NULL);
      if (entry != NULL)
        g_hash_table_insert (entries, g_strdup (id), entry);
    }
  for (guint i = 0; i < subfolders->len; i++)
    {
      const char *name = g_ptr_array_index (subfolders, i);
      g_autofree char *path = g_build_filename (folder, name, NULL);
      g_autofree char *inner = prefix == NULL ? g_strdup (name) : g_strconcat (prefix, "-", name, NULL);
      walk (entries, path, inner, seen);
    }
}

static gboolean
no_app (gpointer key, gpointer value, gpointer data)
{
  const CoreDesktopEntry *entry = value;
  return !entry->application || entry->hidden;
}

GHashTable *
core_scan (const char * const *dirs)
{
  GHashTable *entries = g_hash_table_new_full (g_str_hash, g_str_equal, g_free,
                                               (GDestroyNotify) core_desktop_entry_unref);
  g_autoptr (GHashTable) seen = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  for (const char * const *top = dirs; *top != NULL; top++)
    walk (entries, *top, NULL, seen);
  g_hash_table_foreach_remove (entries, no_app, NULL);
  return entries;
}

gboolean
core_entry_installed (const CoreDesktopEntry *entry)
{
  if (*entry->try_exec == '\0')
    return TRUE;
  if (g_path_is_absolute (entry->try_exec))
    return g_file_test (entry->try_exec, G_FILE_TEST_IS_REGULAR) && access (entry->try_exec, X_OK) == 0;
  g_autofree char *program = g_find_program_in_path (entry->try_exec);
  return program != NULL;
}

static gboolean
any_in (const char * const *desktops, const char * const *names)
{
  for (const char * const *desktop = desktops; *desktop != NULL; desktop++)
    if (g_strv_contains (names, *desktop))
      return TRUE;
  return FALSE;
}

gboolean
core_entry_shows_in (const CoreDesktopEntry *entry, const char * const *desktops)
{
  if (entry->only_show_in[0] != NULL && !any_in (desktops, (const char * const *) entry->only_show_in))
    return FALSE;
  return !any_in (desktops, (const char * const *) entry->not_show_in);
}

/* The installed apps ------------------------------------------------------------ */

CoreApps *
core_apps_new (const char * const *envp)
{
  CoreApps *apps = g_new0 (CoreApps, 1);
  apps->dirs = core_application_dirs (envp);
  const char *current = g_environ_getenv ((char **) envp, "XDG_CURRENT_DESKTOP");
  GPtrArray *desktops = g_ptr_array_new ();
  if (current != NULL)
    {
      g_auto (GStrv) parts = g_strsplit (current, ":", -1);
      for (char **part = parts; *part != NULL; part++)
        if (**part != '\0')
          g_ptr_array_add (desktops, g_strdup (*part));
    }
  g_ptr_array_add (desktops, NULL);
  apps->desktops = (GStrv) g_ptr_array_free (desktops, FALSE);
  core_apps_scan (apps);
  return apps;
}

void
core_apps_free (CoreApps *apps)
{
  g_strfreev (apps->dirs);
  g_strfreev (apps->desktops);
  g_clear_pointer (&apps->entries, g_hash_table_unref);
  g_free (apps);
}

void
core_apps_scan (CoreApps *apps)
{
  g_clear_pointer (&apps->entries, g_hash_table_unref);
  apps->entries = core_scan ((const char * const *) apps->dirs);
}

CoreDesktopEntry *
core_apps_find (CoreApps *apps, const char *app_id)
{
  g_autofree char *id = core_with_suffix (app_id);
  CoreDesktopEntry *entry = g_hash_table_lookup (apps->entries, id);
  if (entry == NULL || !core_entry_installed (entry)
      || !core_entry_shows_in (entry, (const char * const *) apps->desktops))
    return NULL;
  return entry;
}

GHashTable *
core_apps_known (CoreApps *apps)
{
  GHashTable *known = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  GHashTableIter iter;
  gpointer id;
  g_hash_table_iter_init (&iter, apps->entries);
  while (g_hash_table_iter_next (&iter, &id, NULL))
    if (core_apps_find (apps, id) != NULL)
      g_hash_table_add (known, g_strdup (id));
  return known;
}

typedef struct {
  CoreDesktopEntry *entry;
  char *folded;  /* case does not order names, even in the C locale */
  char *exact;
} SortKey;

static void
sort_key_clear (gpointer data)
{
  SortKey *key = data;
  g_free (key->folded);
  g_free (key->exact);
}

static int
by_name (gconstpointer a, gconstpointer b)
{
  const SortKey *x = a, *y = b;
  int order = strcmp (x->folded, y->folded);
  if (order == 0)
    order = strcmp (x->exact, y->exact);
  return order != 0 ? order : strcmp (x->entry->id, y->entry->id);
}

GPtrArray *
core_apps_shown (CoreApps *apps)
{
  g_autoptr (GArray) keys = g_array_new (FALSE, FALSE, sizeof (SortKey));
  g_array_set_clear_func (keys, sort_key_clear);
  GHashTableIter iter;
  gpointer id;
  g_hash_table_iter_init (&iter, apps->entries);
  while (g_hash_table_iter_next (&iter, &id, NULL))
    {
      CoreDesktopEntry *entry = core_apps_find (apps, id);
      if (entry == NULL || entry->no_display)
        continue;
      g_autofree char *folded = g_utf8_casefold (entry->name, -1);
      SortKey key = { entry, g_utf8_collate_key (folded, -1), g_utf8_collate_key (entry->name, -1) };
      g_array_append_val (keys, key);
    }
  g_array_sort (keys, by_name);
  GPtrArray *shown = g_ptr_array_sized_new (keys->len);
  for (guint i = 0; i < keys->len; i++)
    g_ptr_array_add (shown, g_array_index (keys, SortKey, i).entry);
  return shown;
}

/* Adds the folders in folder, and the folders in them, each once. */
static void
add_folders (GPtrArray *dirs, const char *folder, GHashTable *seen)
{
  g_autoptr (GPtrArray) names = sorted_names (folder);
  if (names == NULL)
    return;
  for (guint i = 0; i < names->len; i++)
    {
      g_autofree char *path = g_build_filename (folder, g_ptr_array_index (names, i), NULL);
      if (!seen_before (seen, path))
        {
          g_ptr_array_add (dirs, g_strdup (path));
          add_folders (dirs, path, seen);
        }
    }
}

GStrv
core_apps_watched_dirs (CoreApps *apps)
{
  GPtrArray *dirs = g_ptr_array_new ();
  g_autoptr (GHashTable) seen = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  for (char **top = apps->dirs; *top != NULL; top++)
    {
      /* Watched there or not: a folder that comes is noticed. */
      g_ptr_array_add (dirs, g_strdup (*top));
      if (!seen_before (seen, *top))
        add_folders (dirs, *top, seen);
    }
  g_ptr_array_add (dirs, NULL);
  return (GStrv) g_ptr_array_free (dirs, FALSE);
}

/* Starting ----------------------------------------------------------------------- */

GStrv
core_split_exec (const char *line)
{
  GPtrArray *words = g_ptr_array_new ();
  g_autoptr (GString) word = g_string_new (NULL);
  gboolean quoted = FALSE, in_word = FALSE;
  for (const char *c = line; *c != '\0'; c++)
    {
      if (quoted)
        {
          if (*c == '\\' && c[1] != '\0')
            g_string_append_c (word, *++c);
          else if (*c == '"')
            quoted = FALSE;
          else
            g_string_append_c (word, *c);
        }
      else if (*c == '"')
        quoted = in_word = TRUE;
      else if (g_ascii_isspace (*c))
        {
          if (in_word)
            g_ptr_array_add (words, g_strdup (word->str));
          g_string_truncate (word, 0);
          in_word = FALSE;
        }
      else
        {
          g_string_append_c (word, *c);
          in_word = TRUE;
        }
    }
  if (in_word)
    g_ptr_array_add (words, g_strdup (word->str));
  g_ptr_array_add (words, NULL);
  return (GStrv) g_ptr_array_free (words, FALSE);
}

/* A URI from a URI or an absolute path. */
static char *
as_uri (const char *text, GError **error)
{
  if (g_path_is_absolute (text))
    {
      g_autoptr (GError) local = NULL;
      char *uri = g_filename_to_uri (text, NULL, &local);
      if (uri == NULL)
        g_set_error (error, CORE_DESKTOP_ERROR, CORE_DESKTOP_ERROR_INVALID_URI, "'%s' is not a file name: %s",
                     text, local->message);
      return uri;
    }
  /* Interned by GLib: not freed. */
  const char *scheme = *text == '\0' ? NULL : g_uri_peek_scheme (text);
  if (scheme == NULL)
    {
      g_set_error (error, CORE_DESKTOP_ERROR, CORE_DESKTOP_ERROR_INVALID_URI,
                   "'%s' is neither a URI nor an absolute path", text);
      return NULL;
    }
  return g_strdup (text);
}

static char *
as_path (const char *uri, GError **error)
{
  g_autofree char *host = NULL;
  char *path = g_filename_from_uri (uri, &host, NULL);
  if (path == NULL)
    {
      g_set_error (error, CORE_DESKTOP_ERROR, CORE_DESKTOP_ERROR_INVALID_URI,
                   "the app opens files only, and %s is not a local file", uri);
      return NULL;
    }
  if (host != NULL && !g_str_equal (host, "localhost"))
    {
      g_free (path);
      g_set_error (error, CORE_DESKTOP_ERROR, CORE_DESKTOP_ERROR_INVALID_URI,
                   "the app opens files only, and %s is on another computer", uri);
      return NULL;
    }
  return path;
}

/* %c, %k and %% inside an argument; other field codes are dropped. */
static char *
expand_word (const char *word, const CoreDesktopEntry *entry)
{
  GString *out = g_string_new (NULL);
  for (const char *c = word; *c != '\0'; c++)
    {
      if (*c != '%' || c[1] == '\0')
        {
          g_string_append_c (out, *c);
          continue;
        }
      c++;
      if (*c == '%')
        g_string_append_c (out, '%');
      else if (*c == 'c')
        g_string_append (out, entry->name);
      else if (*c == 'k')
        g_string_append (out, entry->path);
    }
  return g_string_free (out, FALSE);
}

static gboolean
is_one_of (const char *word, const char * const *codes)
{
  return g_strv_contains (codes, word);
}

static const char *const FILE_CODES[] = { "%f", "%F", NULL };
static const char *const URI_CODES[] = { "%u", "%U", NULL };
static const char *const SINGLE_CODES[] = { "%f", "%u", NULL };
/* Deprecated field codes, which a launcher drops. */
static const char *const DROPPED[] = { "%d", "%D", "%n", "%N", "%v", "%m", NULL };

static gboolean
any_word (const char * const *words, const char * const *codes)
{
  for (const char * const *word = words; *word != NULL; word++)
    if (is_one_of (*word, codes))
      return TRUE;
  return FALSE;
}

static gboolean
no_command (const CoreDesktopEntry *entry, GError **error)
{
  g_set_error (error, CORE_DESKTOP_ERROR, CORE_DESKTOP_ERROR_NO_COMMAND, "%s has no command (Exec)", entry->id);
  return FALSE;
}

/* One command line, for the URIs in group (paths: the same as files, or
 * NULL if the app takes URIs). NULL with error. */
static GStrv
command (const CoreDesktopEntry *entry, const char * const *words, GPtrArray *group, GPtrArray *paths,
         GError **error)
{
  g_autoptr (GStrvBuilder) argv = g_strv_builder_new ();
  guint count = 0;
  /* Its window opens with the app's name as its title, by which the shell
   * knows it from the terminal's own. Debian's policy asks every
   * x-terminal-emulator to take -T and -e. */
  if (entry->terminal)
    g_strv_builder_add_many (argv, "x-terminal-emulator", "-T", entry->name, "-e", NULL);
  for (const char * const *word = words; *word != NULL; word++)
    {
      if (is_one_of (*word, FILE_CODES))
        for (guint i = 0; i < group->len; i++)
          {
            const char *uri = g_ptr_array_index (group, i);
            if (paths != NULL)
              g_strv_builder_add (argv, g_ptr_array_index (paths, i));
            else
              {
                g_autofree char *path = as_path (uri, error);
                if (path == NULL)
                  return NULL;
                g_strv_builder_add (argv, path);
              }
            count++;
          }
      else if (is_one_of (*word, URI_CODES))
        for (guint i = 0; i < group->len; i++, count++)
          g_strv_builder_add (argv, g_ptr_array_index (group, i));
      else if (g_str_equal (*word, "%i"))
        {
          if (*entry->icon != '\0')
            {
              g_strv_builder_add_many (argv, "--icon", entry->icon, NULL);
              count += 2;
            }
        }
      else if (is_one_of (*word, DROPPED))
        continue;
      else
        {
          g_strv_builder_take (argv, expand_word (*word, entry));
          count++;
        }
    }
  if (count == 0)
    {
      no_command (entry, error);
      return NULL;
    }
  return g_strv_builder_end (argv);
}

GPtrArray *
core_commands (const CoreDesktopEntry *entry, const char * const *uris, GError **error)
{
  g_auto (GStrv) words = core_split_exec (entry->exec);
  if (words[0] == NULL)
    {
      no_command (entry, error);
      return NULL;
    }
  const char * const *w = (const char * const *) words;

  g_autoptr (GPtrArray) all = g_ptr_array_new_with_free_func (g_free);
  for (const char * const *uri = uris; uri != NULL && *uri != NULL; uri++)
    {
      char *u = as_uri (*uri, error);
      if (u == NULL)
        return NULL;
      g_ptr_array_add (all, u);
    }
  /* An app that takes files gets each as a path; one that takes URIs and
   * also names files (both codes) gets them as paths where it says so. */
  gboolean takes_files = any_word (w, FILE_CODES) && !any_word (w, URI_CODES);
  g_autoptr (GPtrArray) paths = NULL;
  if (takes_files)
    {
      paths = g_ptr_array_new_with_free_func (g_free);
      for (guint i = 0; i < all->len; i++)
        {
          char *path = as_path (g_ptr_array_index (all, i), error);
          if (path == NULL)
            return NULL;
          g_ptr_array_add (paths, path);
        }
    }

  g_autoptr (GPtrArray) lines = g_ptr_array_new_with_free_func ((GDestroyNotify) g_strfreev);
  if (all->len > 0 && any_word (w, SINGLE_CODES))
    {
      /* One file or URL at a time: one command for each. */
      for (guint i = 0; i < all->len; i++)
        {
          g_autoptr (GPtrArray) group = g_ptr_array_new ();
          g_ptr_array_add (group, g_ptr_array_index (all, i));
          g_autoptr (GPtrArray) group_paths = NULL;
          if (paths != NULL)
            {
              group_paths = g_ptr_array_new ();
              g_ptr_array_add (group_paths, g_ptr_array_index (paths, i));
            }
          GStrv line = command (entry, w, group, group_paths, error);
          if (line == NULL)
            return NULL;
          g_ptr_array_add (lines, line);
        }
    }
  else
    {
      GStrv line = command (entry, w, all, paths, error);
      if (line == NULL)
        return NULL;
      g_ptr_array_add (lines, line);
    }
  return g_steal_pointer (&lines);
}

char *
core_working_directory (const CoreDesktopEntry *entry, const char *home)
{
  if (*entry->working_directory != '\0' && g_file_test (entry->working_directory, G_FILE_TEST_IS_DIR))
    return g_strdup (entry->working_directory);
  return g_strdup (home != NULL ? home : g_get_home_dir ());
}
