#define _GNU_SOURCE
#include "apps.h"

#include "files.h"

#include <errno.h>
#include <fcntl.h>
#include <glib/gstdio.h>
#include <signal.h>
#include <string.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>

#define GROUP "App"
#define OURS "X-mFruit-App"

Apps *
apps_new (void)
{
  Apps *apps = g_new0 (Apps, 1);
  apps->folder = g_build_filename (g_get_user_data_dir (), "mfruitos", "apps", NULL);
  apps->entries = g_build_filename (g_get_user_data_dir (), "applications", NULL);
  apps->root = g_strdup ("");
  apps->program = g_strdup (MFRUIT_APP);
  apps->trial_ms = 10000;
#ifdef APP_TESTING
  if (g_getenv ("MFRUIT_APP_ROOT") != NULL)
    {
      g_free (apps->root);
      apps->root = g_strdup (g_getenv ("MFRUIT_APP_ROOT"));
    }
  if (g_getenv ("MFRUIT_APP_TRIAL") != NULL)
    apps->trial_ms = atoi (g_getenv ("MFRUIT_APP_TRIAL"));
#endif
  return apps;
}

void
apps_free (Apps *apps)
{
  g_free (apps->folder);
  g_free (apps->entries);
  g_free (apps->root);
  g_free (apps->program);
  g_free (apps);
}

void
app_state_free (AppState *state)
{
  g_free (state->id);
  g_free (state->current);
  g_free (state->previous);
  g_free (state);
}

static char *
in_app (Apps *apps, const char *id, const char *name)
{
  return g_build_filename (apps->folder, id, name, NULL);
}

static char *
version_folder (Apps *apps, const char *id, const char *version)
{
  return g_build_filename (apps->folder, id, "versions", version, NULL);
}

char *
apps_get_data (Apps *apps, const char *id)
{
  return in_app (apps, id, "data");
}

static gboolean
is_there (const char *path)
{
  return g_file_test (path, G_FILE_TEST_EXISTS) || g_file_test (path, G_FILE_TEST_IS_SYMLINK);
}

static gboolean
move (const char *from, const char *to, GError **error)
{
  if (g_rename (from, to) == 0)
    return TRUE;
  const int number = errno;
  g_set_error (error, G_FILE_ERROR, g_file_error_from_errno (number), "cannot rename %s: %s", from, g_strerror (number));
  return FALSE;
}

static gboolean
make_folder (const char *path, GError **error)
{
  if (g_mkdir_with_parents (path, 0700) == 0)
    return TRUE;
  const int number = errno;
  g_set_error (error, G_FILE_ERROR, g_file_error_from_errno (number), "cannot make %s: %s", path, g_strerror (number));
  return FALSE;
}

/* The state ----------------------------------------------------------------- */

static gboolean
is_folder_name (const char *name)
{
  return name != NULL && name[0] != '\0' && name[0] != '.' && strchr (name, '/') == NULL;
}

AppState *
apps_get_state (Apps *apps, const char *id, GError **error)
{
  if (!app_id_is_valid (id))
    {
      g_set_error (error, APP_ERROR, 0, "\"%s\" is not the ID of an app, such as org.example.Clock", id);
      return NULL;
    }
  g_autofree char *path = in_app (apps, id, "state");
  g_autoptr (GKeyFile) keys = g_key_file_new ();
  g_autoptr (GError) wrong = NULL;
  if (!g_key_file_load_from_file (keys, path, G_KEY_FILE_NONE, &wrong))
    {
      if (g_error_matches (wrong, G_FILE_ERROR, G_FILE_ERROR_NOENT))
        g_set_error (error, G_FILE_ERROR, G_FILE_ERROR_NOENT, "%s is not installed", id);
      else
        g_propagate_error (error, g_steal_pointer (&wrong));
      return NULL;
    }
  g_autoptr (AppState) state = g_new0 (AppState, 1);
  state->id = g_strdup (id);
  state->current = g_key_file_get_string (keys, GROUP, "Current", NULL);
  state->previous = g_key_file_get_string (keys, GROUP, "Previous", NULL);
  state->trial = g_key_file_get_boolean (keys, GROUP, "Trial", NULL);
  state->restore = g_key_file_get_boolean (keys, GROUP, "Restore", NULL);
  if (state->previous == NULL)
    state->previous = g_strdup ("");
  if (!is_folder_name (state->current) || (state->previous[0] != '\0' && !is_folder_name (state->previous)))
    {
      g_set_error (error, APP_ERROR, 0, "%s is damaged", path);
      return NULL;
    }
  return g_steal_pointer (&state);
}

/* The one step that counts. All it names is on the disk before, and it is
 * itself when this returns. */
static gboolean
write_state (Apps *apps, const AppState *state, GError **error)
{
  g_autofree char *path = in_app (apps, state->id, "state");
  g_autoptr (GKeyFile) keys = g_key_file_new ();
  g_key_file_set_string (keys, GROUP, "Current", state->current);
  g_key_file_set_string (keys, GROUP, "Previous", state->previous);
  g_key_file_set_boolean (keys, GROUP, "Trial", state->trial);
  g_key_file_set_boolean (keys, GROUP, "Restore", state->restore);
  gsize length;
  g_autofree char *text = g_key_file_to_data (keys, &length, NULL);
  if (!app_flush (apps->folder, error))
    return FALSE;
  app_step ();
  if (!g_file_set_contents_full (path, text, length, G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, 0600, error))
    return FALSE;
  app_step ();
  return app_flush (apps->folder, error);
}

AppManifest *
apps_get_manifest (Apps *apps, const AppState *state, GError **error)
{
  g_autofree char *folder = version_folder (apps, state->id, state->current);
  return app_manifest_load (folder, error);
}

/* The desktop file ---------------------------------------------------------- */

static char *
entry_path (Apps *apps, const char *id)
{
  g_autofree char *name = g_strconcat (id, ".desktop", NULL);
  return g_build_filename (apps->entries, name, NULL);
}

static gboolean
is_ours (const char *path)
{
  g_autoptr (GKeyFile) keys = g_key_file_new ();
  return g_key_file_load_from_file (keys, path, G_KEY_FILE_NONE, NULL)
         && g_key_file_get_boolean (keys, G_KEY_FILE_DESKTOP_GROUP, OURS, NULL);
}

/* The person's desktop files go before the system's: an app must not take the
 * place of another one. */
static gboolean
check_id_is_free (Apps *apps, const char *id, GError **error)
{
  g_autofree char *own = entry_path (apps, id);
  gboolean taken = is_there (own) && !is_ours (own);
  g_autofree char *name = g_strconcat (id, ".desktop", NULL);
  const char * const *folders = g_get_system_data_dirs ();
  for (guint i = 0; !taken && folders[i] != NULL; i++)
    {
      g_autofree char *path = g_build_filename (folders[i], "applications", name, NULL);
      taken = is_there (path);
    }
  g_autofree char *system = g_strconcat (apps->root, "/usr/share/mfruitos/applications/", name, NULL);
  if (!taken && !is_there (system))
    return TRUE;
  g_set_error (error, APP_ERROR, 0, "another app on this computer is called %s already", id);
  return FALSE;
}

static const char *
desktop_category (const char *category)
{
  static const char * const pairs[][2] = {
    { "games", "Game;" }, { "graphics", "Graphics;" }, { "internet", "Network;" }, { "media", "AudioVideo;" },
    { "office", "Office;" }, { "coding", "Development;" }, { "science", "Education;Science;" },
    { "education", "Education;" }, { "utilities", "Utility;" }, { "system", "System;" },
  };
  for (guint i = 0; i < G_N_ELEMENTS (pairs); i++)
    if (g_str_equal (category, pairs[i][0]))
      return pairs[i][1];
  return "Utility;";
}

char *
apps_get_icon (Apps *apps, const AppState *state, const AppManifest *manifest)
{
  g_autofree char *folder = version_folder (apps, state->id, state->current);
  return g_build_filename (folder, manifest->icon, NULL);
}

static gboolean
write_entry (Apps *apps, const AppState *state, GError **error)
{
  g_autoptr (AppManifest) manifest = apps_get_manifest (apps, state, error);
  if (manifest == NULL)
    return FALSE;
  g_autofree char *icon = apps_get_icon (apps, state, manifest);
  g_autofree char *command = g_strdup_printf ("%s run %s", apps->program, state->id);
  g_autoptr (GKeyFile) keys = g_key_file_new ();
  const char *group = G_KEY_FILE_DESKTOP_GROUP;
  g_key_file_set_string (keys, group, "Type", "Application");
  g_key_file_set_string (keys, group, "Name", manifest->name);
  if (manifest->description[0] != '\0')
    g_key_file_set_string (keys, group, "Comment", manifest->description);
  g_key_file_set_string (keys, group, "Exec", command);
  g_key_file_set_string (keys, group, "TryExec", apps->program);
  g_key_file_set_string (keys, group, "Icon", icon);
  g_key_file_set_value (keys, group, "Categories", desktop_category (manifest->category));
  g_key_file_set_boolean (keys, group, OURS, TRUE);
  g_autofree char *text = g_key_file_to_data (keys, NULL, NULL);
  g_autofree char *path = entry_path (apps, state->id);
  g_autofree char *there = NULL;
  if (g_file_get_contents (path, &there, NULL, NULL) && g_str_equal (there, text))
    return TRUE;
  return make_folder (apps->entries, error)
         && g_file_set_contents_full (path, text, -1, G_FILE_SET_CONTENTS_CONSISTENT, 0644, error);
}

/* Locks --------------------------------------------------------------------- */

static int
open_lock (const char *path, GError **error)
{
  const int fd = open (path, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
  if (fd < 0)
    {
      const int number = errno;
      g_set_error (error, G_FILE_ERROR, g_file_error_from_errno (number), "cannot open %s: %s", path, g_strerror (number));
    }
  return fd;
}

/* One change at a time. */
static int
lock_apps (Apps *apps, GError **error)
{
  if (!make_folder (apps->folder, error))
    return -1;
  g_autofree char *path = g_build_filename (apps->folder, ".lock", NULL);
  const int fd = open_lock (path, error);
  while (fd >= 0 && flock (fd, LOCK_EX) != 0 && errno == EINTR)
    ;
  return fd;
}

static gboolean
lock_alone (int fd, guint tries)
{
  for (guint i = 0; i < tries; i++)
    {
      if (flock (fd, LOCK_EX | LOCK_NB) == 0)
        return TRUE;
      g_usleep (50 * 1000);
    }
  return FALSE;
}

/* An app that runs has its lock shared, with every process it started. */
static int
lock_closed_app (Apps *apps, const char *id, GError **error)
{
  g_autofree char *path = in_app (apps, id, "lock");
  const int fd = open_lock (path, error);
  if (fd < 0 || lock_alone (fd, 20))
    return fd;
  g_set_error (error, APP_ERROR, 0, "%s is open: close it first", id);
  close (fd);
  return -1;
}

/* What an earlier command left ---------------------------------------------- */

static gboolean
put_data_back (Apps *apps, AppState *state, GError **error)
{
  g_autofree char *data = in_app (apps, state->id, "data");
  g_autofree char *before = in_app (apps, state->id, "before-update");
  g_autofree char *gone = in_app (apps, state->id, "data.gone");
  if (is_there (before))
    {
      if (is_there (data) && (!app_remove (gone, error) || !move (data, gone, error)))
        return FALSE;
      app_step ();
      if (!move (before, data, error))
        return FALSE;
      app_step ();
    }
  state->restore = FALSE;
  return write_state (apps, state, error);
}

/* Finishes or clears away what is left of an app, whose lock is held alone. */
static gboolean
tidy_app (Apps *apps, const char *id, GError **error)
{
  g_autoptr (GError) missing = NULL;
  g_autoptr (AppState) state = apps_get_state (apps, id, &missing);
  if (state == NULL && !g_error_matches (missing, G_FILE_ERROR, G_FILE_ERROR_NOENT))
    {
      g_propagate_error (error, g_steal_pointer (&missing));
      return FALSE;
    }
  if (state != NULL && state->restore && !put_data_back (apps, state, error))
    return FALSE;
  g_autofree char *versions = in_app (apps, id, "versions");
  g_autoptr (GDir) dir = g_dir_open (versions, 0, NULL);
  const char *name;
  while (dir != NULL && (name = g_dir_read_name (dir)) != NULL)
    {
      if (state != NULL && (g_str_equal (name, state->current) || g_str_equal (name, state->previous)))
        continue;
      g_autofree char *old = g_build_filename (versions, name, NULL);
      if (!app_remove (old, error))
        return FALSE;
      app_step ();
    }
  static const char * const leftovers[] = { "data.gone", "before-update.new" };
  for (guint i = 0; i < G_N_ELEMENTS (leftovers); i++)
    {
      g_autofree char *path = in_app (apps, id, leftovers[i]);
      if (!app_remove (path, error))
        return FALSE;
    }
  g_autofree char *before = in_app (apps, id, "before-update");
  if ((state == NULL || !state->trial) && !app_remove (before, error))
    return FALSE;
  if (state != NULL)
    return write_entry (apps, state, error);
  g_autofree char *entry = entry_path (apps, id);
  if (is_ours (entry) && !app_remove (entry, error))
    return FALSE;
  app_step ();
  g_rmdir (versions);
  /* Without data nothing of it stays. */
  g_autofree char *data = in_app (apps, id, "data");
  g_autofree char *folder = g_build_filename (apps->folder, id, NULL);
  g_rmdir (data);
  return is_there (data) || app_remove (folder, error);
}

/* The folders in apps/, but for those that an installation is unpacked in. */
static GStrv
app_folders (Apps *apps, gboolean remove_unpacked)
{
  g_autoptr (GPtrArray) ids = g_ptr_array_new_with_free_func (g_free);
  g_autoptr (GDir) dir = g_dir_open (apps->folder, 0, NULL);
  const char *name;
  while (dir != NULL && (name = g_dir_read_name (dir)) != NULL)
    if (remove_unpacked && g_str_has_prefix (name, ".new-"))
      {
        g_autofree char *path = g_build_filename (apps->folder, name, NULL);
        app_remove (path, NULL);
      }
    else if (app_id_is_valid (name))
      g_ptr_array_add (ids, g_strdup (name));
  g_ptr_array_sort_values (ids, (GCompareFunc) g_strcmp0);
  g_ptr_array_add (ids, NULL);
  return (GStrv) g_ptr_array_free (g_steal_pointer (&ids), FALSE);
}

/* All apps that are not open; what is wrong with one does not stop another. */
static void
tidy_all (Apps *apps)
{
  g_auto (GStrv) ids = app_folders (apps, TRUE);
  for (guint i = 0; ids[i] != NULL; i++)
    {
      g_autoptr (GError) error = NULL;
      g_autofree char *path = in_app (apps, ids[i], "lock");
      const int fd = open_lock (path, NULL);
      if (fd >= 0 && lock_alone (fd, 1) && !tidy_app (apps, ids[i], &error))
        g_printerr ("mfruit-app: %s: %s\n", ids[i], error->message);
      if (fd >= 0)
        close (fd);
    }
}

GStrv
apps_list (Apps *apps)
{
  g_auto (GStrv) ids = app_folders (apps, FALSE);
  g_autoptr (GStrvBuilder) installed = g_strv_builder_new ();
  for (guint i = 0; ids[i] != NULL; i++)
    {
      g_autofree char *state = in_app (apps, ids[i], "state");
      if (is_there (state))
        g_strv_builder_add (installed, ids[i]);
    }
  return g_strv_builder_end (installed);
}

/* Installing ---------------------------------------------------------------- */

/* The version that is to be there again if the new one does not start: one
 * that has shown that it does, where there is one. */
static char *
version_to_keep (const AppState *old)
{
  if (old == NULL)
    return g_strdup ("");
  return g_strdup (old->trial && old->previous[0] != '\0' ? old->previous : old->current);
}

static gboolean
put_in (Apps *apps, const AppManifest *manifest, const AppState *old, const char *unpacked, GError **error)
{
  g_autofree char *versions = in_app (apps, manifest->id, "versions");
  g_autofree char *data = in_app (apps, manifest->id, "data");
  g_autofree char *before = in_app (apps, manifest->id, "before-update");
  g_autofree char *copy = in_app (apps, manifest->id, "before-update.new");
  if (!make_folder (versions, error) || !make_folder (data, error))
    return FALSE;
  app_step ();
  /* One of an update that has not been started yet is of a version that works. */
  if (old != NULL && !(old->trial && is_there (before)))
    {
      if (!app_copy (data, copy, error))
        return FALSE;
      app_step ();
      if (!app_flush (apps->folder, error) || !move (copy, before, error))
        return FALSE;
      app_step ();
    }
  g_autoptr (AppState) state = g_new0 (AppState, 1);
  state->id = g_strdup (manifest->id);
  state->current = g_strdup_printf ("%s-%06x", manifest->version, g_random_int () & 0xffffff);
  state->previous = version_to_keep (old);
  state->trial = TRUE;
  g_autofree char *folder = g_build_filename (versions, state->current, NULL);
  if (!move (unpacked, folder, error))
    return FALSE;
  app_step ();
  return write_state (apps, state, error);
}

static gboolean
install_unpacked (Apps *apps, const char *unpacked, gboolean update_only, AppsAsk ask, gpointer data, GError **error)
{
  g_autoptr (AppManifest) manifest = app_manifest_load (unpacked, error);
  if (manifest == NULL || !app_manifest_fits (manifest, apps->root, error) || !check_id_is_free (apps, manifest->id, error))
    return FALSE;
  g_autofree char *folder = g_build_filename (apps->folder, manifest->id, NULL);
  if (!make_folder (folder, error))
    return FALSE;
  const int lock = lock_closed_app (apps, manifest->id, error);
  if (lock < 0)
    return FALSE;
  gboolean good = tidy_app (apps, manifest->id, error);
  g_autoptr (GError) missing = NULL;
  g_autoptr (AppState) old = good ? apps_get_state (apps, manifest->id, &missing) : NULL;
  g_autoptr (AppManifest) old_manifest = old != NULL ? apps_get_manifest (apps, old, NULL) : NULL;
  if (good && old == NULL && update_only)
    {
      g_propagate_error (error, g_steal_pointer (&missing));
      good = FALSE;
    }
  if (good && old_manifest != NULL && app_version_compare (manifest->version, old_manifest->version) <= 0)
    {
      g_set_error (error, APP_ERROR, 0, "%s %s is installed already, and this is %s", manifest->name,
                   old_manifest->version, manifest->version);
      good = FALSE;
    }
  if (good && !ask (manifest, old_manifest, data))
    {
      g_set_error (error, APP_ERROR, 0, "nothing was changed");
      good = FALSE;
    }
  /* Tidying can have taken the lock's file away with the folder. */
  close (lock);
  if (good && make_folder (folder, error))
    {
      g_autofree char *path = in_app (apps, manifest->id, "lock");
      const int again = open_lock (path, error);
      good = again >= 0 && lock_alone (again, 20) && put_in (apps, manifest, old, unpacked, error);
      if (again >= 0)
        close (again);
    }
  else
    good = FALSE;
  return good;
}

gboolean
apps_install (Apps *apps, const char *package, gboolean update_only, AppsAsk ask, gpointer data, GError **error)
{
  const int lock = lock_apps (apps, error);
  if (lock < 0)
    return FALSE;
  tidy_all (apps);
  g_autofree char *unpacked = g_build_filename (apps->folder, ".new-XXXXXX", NULL);
  gboolean good = g_mkdtemp_full (unpacked, 0755) != NULL;
  if (!good)
    g_set_error (error, G_FILE_ERROR, g_file_error_from_errno (errno), "cannot make %s: %s", unpacked, g_strerror (errno));
  good = good && app_unpack (package, unpacked, error);
  if (good)
    app_step ();
  good = good && install_unpacked (apps, unpacked, update_only, ask, data, error);
  /* The rest follows from the state; so does taking away what failed. */
  tidy_all (apps);
  close (lock);
  return good;
}

/* Going back and taking away ------------------------------------------------ */

/* Calls change() with the app closed, tidied and locked. */
static gboolean
change_app (Apps *apps, const char *id, gboolean (*change) (Apps *, AppState *, GError **), GError **error)
{
  const int all = lock_apps (apps, error);
  if (all < 0)
    return FALSE;
  gboolean good = FALSE;
  g_autoptr (AppState) state = apps_get_state (apps, id, error);
  const int lock = state != NULL ? lock_closed_app (apps, id, error) : -1;
  if (lock >= 0 && tidy_app (apps, id, error))
    {
      g_clear_pointer (&state, app_state_free);
      state = apps_get_state (apps, id, error);
      good = state != NULL && change (apps, state, error) && tidy_app (apps, id, error);
    }
  if (lock >= 0)
    close (lock);
  close (all);
  return good;
}

static gboolean
go_back (Apps *apps, AppState *state, GError **error)
{
  if (state->previous[0] == '\0')
    {
      g_set_error (error, APP_ERROR, 0, "there is no version of %s before this one", state->id);
      return FALSE;
    }
  char *newer = state->current;
  state->current = state->previous;
  state->previous = newer;
  state->trial = FALSE;
  return write_state (apps, state, error);
}

gboolean
apps_roll_back (Apps *apps, const char *id, GError **error)
{
  return change_app (apps, id, go_back, error);
}

static gboolean
take_away (Apps *apps, AppState *state, GError **error)
{
  g_autofree char *path = in_app (apps, state->id, "state");
  if (!app_remove (path, error))
    return FALSE;
  app_step ();
  return app_flush (apps->folder, error);
}

static gboolean
delete_data (Apps *apps, const char *id, GError **error)
{
  const int all = lock_apps (apps, error);
  if (all < 0)
    return FALSE;
  g_autofree char *state = in_app (apps, id, "state");
  g_autofree char *folder = g_build_filename (apps->folder, id, NULL);
  gboolean good = !is_there (state);
  if (!good)
    g_set_error (error, APP_ERROR, 0, "%s was installed again", id);
  good = good && app_remove (folder, error) && app_flush (apps->folder, error);
  close (all);
  return good;
}

gboolean
apps_uninstall (Apps *apps, const char *id, gboolean with_data, GError **error)
{
  g_autoptr (GError) missing = NULL;
  g_autofree char *data = app_id_is_valid (id) ? apps_get_data (apps, id) : NULL;
  if (!change_app (apps, id, take_away, &missing))
    {
      /* Its data can still be there from when it was uninstalled. */
      if (!with_data || data == NULL || !is_there (data) || !g_error_matches (missing, G_FILE_ERROR, G_FILE_ERROR_NOENT))
        {
          g_propagate_error (error, g_steal_pointer (&missing));
          return FALSE;
        }
    }
  return !with_data || delete_data (apps, id, error);
}

/* Starting ------------------------------------------------------------------ */

static void
become (const char *path, char **arguments)
{
  g_autoptr (GPtrArray) argv = g_ptr_array_new ();
  g_ptr_array_add (argv, (gpointer) path);
  for (guint i = 0; arguments != NULL && arguments[i] != NULL; i++)
    g_ptr_array_add (argv, arguments[i]);
  g_ptr_array_add (argv, NULL);
  execv (path, (char **) argv->pdata);
  g_printerr ("mfruit-app: cannot start %s: %s\n", path, g_strerror (errno));
}

/* Tells the app where things are; returns its program. */
static char *
set_up (const AppManifest *manifest, const char *folder, const char *data)
{
  g_setenv ("MFRUIT_APP_ID", manifest->id, TRUE);
  g_setenv ("MFRUIT_APP_VERSION", manifest->version, TRUE);
  g_setenv ("MFRUIT_APP_DIR", folder, TRUE);
  g_setenv ("MFRUIT_APP_DATA", data, TRUE);
  return g_build_filename (folder, manifest->entrypoint, NULL);
}

/* The program of the version in use, with the environment it gets. */
static char *
prepare (Apps *apps, const AppState *state, GError **error)
{
  g_autoptr (AppManifest) manifest = apps_get_manifest (apps, state, error);
  if (manifest == NULL)
    return NULL;
  g_autofree char *folder = version_folder (apps, state->id, state->current);
  g_autofree char *data = apps_get_data (apps, state->id);
  if (!make_folder (data, error))
    return NULL;
  return set_up (manifest, folder, data);
}

void
apps_start (const AppManifest *manifest, const char *folder, const char *data, char **arguments)
{
  g_autofree char *program = set_up (manifest, folder, data);
  become (program, arguments);
}

/* Whether it ended by itself with an error, and not because it was asked to. */
static gboolean
has_failed (int status)
{
  if (WIFEXITED (status))
    return WEXITSTATUS (status) != 0;
  return WTERMSIG (status) != SIGTERM && WTERMSIG (status) != SIGINT && WTERMSIG (status) != SIGHUP
         && WTERMSIG (status) != SIGKILL;
}

static int
exit_status (int status)
{
  return WIFEXITED (status) ? WEXITSTATUS (status) : 128 + WTERMSIG (status);
}

/* Waits for a child at most so long; whether it ended. */
static gboolean
wait_for (pid_t child, gint64 ms, int *status)
{
  const gint64 until = g_get_monotonic_time () + ms * 1000;
  for (;;)
    {
      const pid_t ended = waitpid (child, status, WNOHANG);
      if (ended == child || (ended < 0 && errno != EINTR))
        return TRUE;
      if (g_get_monotonic_time () >= until)
        return FALSE;
      g_usleep (50 * 1000);
    }
}

/* The new version has shown that it starts. */
static void
settle (Apps *apps, AppState *state)
{
  g_autoptr (GError) error = NULL;
  g_autofree char *before = in_app (apps, state->id, "before-update");
  state->trial = FALSE;
  if (!write_state (apps, state, &error) || !app_remove (before, &error))
    g_printerr ("mfruit-app: %s\n", error->message);
}

/* The version before is used again, with the data of before the update. */
static gboolean
give_up (Apps *apps, AppState *state, int lock, GError **error)
{
  /* It can be open a second time. */
  if (!lock_alone (lock, 60))
    {
      g_set_error (error, APP_ERROR, 0, "it is open a second time: close it");
      return FALSE;
    }
  g_free (state->current);
  state->current = state->previous;
  state->previous = g_strdup ("");
  state->trial = FALSE;
  state->restore = TRUE;
  return write_state (apps, state, error) && tidy_app (apps, state->id, error);
}

static void
tell (const char *title, const char *text)
{
  g_printerr ("mfruit-app: %s. %s\n", title, text);
  g_autoptr (GDBusConnection) bus = g_bus_get_sync (G_BUS_TYPE_SESSION, NULL, NULL);
  if (bus == NULL)
    return;
  g_autoptr (GVariant) reply =
      g_dbus_connection_call_sync (bus, "org.freedesktop.Notifications", "/org/freedesktop/Notifications",
                                   "org.freedesktop.Notifications", "Notify",
                                   g_variant_new ("(susssasa{sv}i)", "mFruit OS", 0, "dialog-warning", title, text, NULL,
                                                  NULL, -1),
                                   NULL, G_DBUS_CALL_FLAGS_NO_AUTO_START, 2000, NULL, NULL);
}

/* Stays with a new version. Returns TRUE when the version before is to be
 * started instead. */
static gboolean
try_version (Apps *apps, AppState *state, const char *program, char **arguments, int lock, int *result)
{
  /* Ctrl+C is the app's, and this goes on until the app ends. */
  signal (SIGINT, SIG_IGN);
  signal (SIGQUIT, SIG_IGN);
  const pid_t child = fork ();
  if (child == 0)
    {
      signal (SIGINT, SIG_DFL);
      signal (SIGQUIT, SIG_DFL);
      become (program, arguments);
      _exit (127);
    }
  int status = 0;
  const gboolean ended = child > 0 && wait_for (child, apps->trial_ms, &status);
  const gboolean failed = child < 0 || (ended && has_failed (status));
  if (!failed && (!ended || WIFEXITED (status)))
    settle (apps, state);
  if (!ended && child > 0)
    while (waitpid (child, &status, 0) < 0 && errno == EINTR)
      ;
  *result = child < 0 ? 1 : exit_status (status);
  signal (SIGINT, SIG_DFL);
  signal (SIGQUIT, SIG_DFL);
  if (!failed)
    return FALSE;

  g_autoptr (AppManifest) manifest = apps_get_manifest (apps, state, NULL);
  const char *name = manifest != NULL ? manifest->name : state->id;
  const char *version = manifest != NULL ? manifest->version : "";
  g_autofree char *title = g_strdup_printf ("%s %s did not start", name, version);
  if (state->previous[0] == '\0')
    {
      tell (title, "There is no version before it.");
      return FALSE;
    }
  g_autoptr (GError) error = NULL;
  if (!give_up (apps, state, lock, &error))
    {
      tell (title, error->message);
      return FALSE;
    }
  g_autoptr (AppManifest) old = apps_get_manifest (apps, state, NULL);
  g_autofree char *text = g_strdup_printf ("Version %s is used again, with your data from before the update.",
                                           old != NULL ? old->version : "before");
  tell (title, text);
  return TRUE;
}

int
apps_run (Apps *apps, const char *id, char **arguments)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (AppState) state = apps_get_state (apps, id, &error);
  if (state == NULL)
    {
      g_printerr ("mfruit-app: %s\n", error->message);
      return 1;
    }
  g_autofree char *path = in_app (apps, id, "lock");
  const int lock = open_lock (path, &error);
  /* The first one to run puts right what a power cut left, and tries a new
   * version; a second one beside it only starts. */
  gboolean first = lock >= 0 && lock_alone (lock, 1);
  if (lock < 0 || (first && !tidy_app (apps, id, &error)))
    {
      g_printerr ("mfruit-app: %s\n", error->message);
      return 1;
    }
  while (flock (lock, LOCK_SH) != 0 && errno == EINTR)
    ;
  /* Kept open in the app and in all it starts. */
  fcntl (lock, F_SETFD, 0);
  for (;;)
    {
      g_clear_pointer (&state, app_state_free);
      state = apps_get_state (apps, id, &error);
      g_autofree char *program = state != NULL ? prepare (apps, state, &error) : NULL;
      if (program == NULL)
        {
          g_printerr ("mfruit-app: %s\n", error->message);
          return 1;
        }
      if (!first || !state->trial)
        {
          become (program, arguments);
          return 127;
        }
      int result;
      if (!try_version (apps, state, program, arguments, lock, &result))
        return result;
      flock (lock, LOCK_SH);
      first = FALSE;
    }
}
