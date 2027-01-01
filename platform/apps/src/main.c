/* mfruit-app: installs, updates, rolls back and removes the person's mFruit OS
 * apps, and starts them. */
#include "apps.h"
#include "author.h"
#include "catalogue.h"
#include "files.h"

#include <langinfo.h>
#include <locale.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char usage[] =
    "Usage: mfruit-app COMMAND\n"
    "\n"
    "  available [--json] [--offline] the apps in mFruit OS's catalogue\n"
    "  install [--yes] FILE|ID        install an app, or update it\n"
    "  update [--yes] FILE|ID         update an app that is installed\n"
    "  rollback ID                    use the version before again, with today's data\n"
    "  uninstall [--delete-data] ID   remove an app; its data stays unless you say so\n"
    "  list                           the installed apps\n"
    "  info ID                        what an app says about itself, and where it is\n"
    "  run ID [ARGUMENT...]           start an app\n"
    "  check FILE                     whether a file is an app for this computer\n"
    "  manifest FILE                  the manifest.json of an app for any computer\n"
    "\n"
    "For who makes an app:\n"
    "  new ID NAME                    make a folder with a small app that works\n"
    "  try FOLDER [ARGUMENT...]       start the app in a folder, without installing it\n"
    "  build FOLDER                   make the app's file, if it would install\n"
    "  publish FILE ADDRESS           ask for a place in mFruit OS's catalogue, for an app on the web\n"
    "\n"
    "Apps are not kept apart from your files: an app can read and change what you can.\n";

static void
print_list (const char *title, GStrv list)
{
  g_autofree char *text = g_strjoinv (", ", list);
  g_print ("  %-13s %s\n", title, text[0] != '\0' ? text : "none");
}

static void
print_manifest (const AppManifest *manifest)
{
  g_print ("%s %s  (%s)\n", manifest->name, manifest->version, manifest->id);
  if (manifest->description[0] != '\0')
    g_print ("  %s\n", manifest->description);
  print_list ("Uses:", manifest->permissions);
  print_list ("Open ports:", manifest->ports);
}

static gboolean
ask (const AppManifest *manifest, const AppManifest *old, gpointer data)
{
  const gboolean yes = GPOINTER_TO_INT (data);
  print_manifest (manifest);
  if (old != NULL)
    g_print ("  %-13s %s\n", "Installed:", old->version);
  g_print ("Its author says so; mFruit OS does not check it. Apps are not kept apart\n"
           "from your files: this app can read and change what you can.\n");
  if (yes)
    return TRUE;
  if (!isatty (STDIN_FILENO))
    {
      g_printerr ("mfruit-app: add --yes to go on without a question\n");
      return FALSE;
    }
  g_print ("%s it? [y/N] ", old != NULL ? "Update" : "Install");
  fflush (stdout);
  char answer[16];
  return fgets (answer, sizeof answer, stdin) != NULL && g_ascii_tolower (answer[0]) == 'y';
}

static gboolean
check (Apps *apps, const char *package, gboolean any_computer, GError **error)
{
  g_autofree char *folder = g_dir_make_tmp ("mfruit-app-XXXXXX", error);
  if (folder == NULL)
    return FALSE;
  g_autoptr (AppManifest) manifest = app_unpack (package, folder, error) ? app_manifest_load (folder, error) : NULL;
  gboolean good = manifest != NULL && (any_computer || app_manifest_fits (manifest, apps->root, error));
  if (good && any_computer)
    {
      g_autofree char *path = g_build_filename (folder, "manifest.json", NULL);
      g_autofree char *text = NULL;
      good = g_file_get_contents (path, &text, NULL, error);
      if (good)
        fputs (text, stdout);
    }
  else if (good)
    print_manifest (manifest);
  app_remove (folder, NULL);
  return good;
}

static gboolean
info (Apps *apps, const char *id, GError **error)
{
  g_autoptr (AppState) state = apps_get_state (apps, id, error);
  g_autoptr (AppManifest) manifest = state != NULL ? apps_get_manifest (apps, state, error) : NULL;
  if (manifest == NULL)
    return FALSE;
  print_manifest (manifest);
  if (state->trial)
    g_print ("  %-13s this version has not been started yet\n", "New:");
  if (state->previous[0] != '\0')
    {
      g_autofree char *before = g_strndup (state->previous, strcspn (state->previous, "-"));
      g_print ("  %-13s %s\n", "Kept version:", before);
    }
  g_autofree char *data = apps_get_data (apps, id);
  g_print ("  %-13s %s\n", "Data:", data);
  return TRUE;
}

static void
list (Apps *apps)
{
  g_auto (GStrv) ids = apps_list (apps);
  if (ids[0] == NULL)
    g_print ("No mFruit OS apps are installed.\n");
  for (guint i = 0; ids[i] != NULL; i++)
    {
      g_autoptr (GError) error = NULL;
      g_autoptr (AppState) state = apps_get_state (apps, ids[i], &error);
      g_autoptr (AppManifest) manifest = state != NULL ? apps_get_manifest (apps, state, &error) : NULL;
      if (manifest != NULL)
        g_print ("%s  %s  %s\n", ids[i], manifest->version, manifest->name);
      else
        g_print ("%s  damaged: %s\n", ids[i], error->message);
    }
}

/* The apps in the catalogue: in the newest one, or without a connection in the
 * one that is here. */
static gboolean
available (Apps *apps, gboolean offline, GError **error)
{
  g_autoptr (GError) wrong = NULL;
  if (!offline && !catalogue_refresh (apps, &wrong))
    g_printerr ("mfruit-app: there is no newer catalogue: %s\n", wrong->message);
  g_autoptr (GPtrArray) catalogue = catalogue_load (apps, error);
  if (catalogue == NULL)
    return FALSE;
  if (catalogue->len == 0)
    g_print ("The catalogue has no apps yet.\n");
  for (guint i = 0; i < catalogue->len; i++)
    {
      const CatalogueApp *app = catalogue->pdata[i];
      g_autoptr (GError) unfit = NULL;
      g_autoptr (AppState) state = apps_get_state (apps, app->manifest->id, NULL);
      g_autoptr (AppManifest) installed = state != NULL ? apps_get_manifest (apps, state, NULL) : NULL;
      g_autofree char *note = NULL;
      if (!app_manifest_fits (app->manifest, apps->root, &unfit))
        note = g_strdup_printf ("  (%s)", unfit->message);
      else if (installed != NULL && app_version_compare (installed->version, app->manifest->version) < 0)
        note = g_strdup_printf ("  (update: %s is installed)", installed->version);
      else if (installed != NULL)
        note = g_strdup ("  (installed)");
      g_print ("%s  %s  %s%s\n", app->manifest->id, app->manifest->version, app->manifest->name,
               note != NULL ? note : "");
    }
  return TRUE;
}

static void
add_strings (JsonBuilder *json, const char *name, GStrv list)
{
  json_builder_set_member_name (json, name);
  json_builder_begin_array (json);
  for (guint i = 0; list[i] != NULL; i++)
    json_builder_add_string_value (json, list[i]);
  json_builder_end_array (json);
}

static void
add_string (JsonBuilder *json, const char *name, const char *value)
{
  json_builder_set_member_name (json, name);
  json_builder_add_string_value (json, value);
}

/* The version that rollback would bring, if that is an older one; or "". */
static char *
version_before (const AppState *state, const char *installed)
{
  g_autofree char *before = state != NULL ? g_strndup (state->previous, strcspn (state->previous, "-")) : g_strdup ("");
  return g_strdup (before[0] != '\0' && app_version_compare (before, installed) < 0 ? before : "");
}

static void
add_app (JsonBuilder *json, const AppManifest *manifest, const AppState *state, const char *installed, const char *icon,
         gint64 size, const char *unfit)
{
  g_autofree char *before = version_before (state, installed);
  json_builder_begin_object (json);
  add_string (json, "id", manifest->id);
  add_string (json, "name", manifest->name);
  add_string (json, "description", manifest->description);
  add_string (json, "category", manifest->category);
  add_string (json, "version", manifest->version);
  add_string (json, "installed", installed);
  json_builder_set_member_name (json, "update");
  json_builder_add_boolean_value (json, installed[0] != '\0' && app_version_compare (installed, manifest->version) < 0);
  add_string (json, "before", before);
  add_string (json, "icon", icon);
  add_strings (json, "permissions", manifest->permissions);
  add_strings (json, "ports", manifest->ports);
  json_builder_set_member_name (json, "size");
  json_builder_add_int_value (json, size);
  add_string (json, "unfit", unfit);
  json_builder_end_object (json);
}

/* The same for a program, mFruit Store, with the apps that are installed and
 * in no catalogue. "problem" says why the catalogue is an old one, or none. */
static void
available_json (Apps *apps, gboolean offline)
{
  g_autoptr (GError) wrong = NULL;
  if (!offline)
    catalogue_refresh (apps, &wrong);
  g_autoptr (GPtrArray) catalogue = catalogue_load (apps, wrong == NULL ? &wrong : NULL);
  g_autoptr (JsonBuilder) json = json_builder_new ();
  json_builder_begin_object (json);
  add_string (json, "problem", wrong != NULL ? wrong->message : "");
  json_builder_set_member_name (json, "apps");
  json_builder_begin_array (json);
  for (guint i = 0; catalogue != NULL && i < catalogue->len; i++)
    {
      const CatalogueApp *app = catalogue->pdata[i];
      g_autoptr (GError) unfit = NULL;
      g_autoptr (AppState) state = apps_get_state (apps, app->manifest->id, NULL);
      g_autoptr (AppManifest) installed = state != NULL ? apps_get_manifest (apps, state, NULL) : NULL;
      g_autofree char *icon = catalogue_icon (app);
      app_manifest_fits (app->manifest, apps->root, &unfit);
      add_app (json, app->manifest, state, installed != NULL ? installed->version : "", icon, app->size,
               unfit != NULL ? unfit->message : "");
    }
  g_auto (GStrv) ids = apps_list (apps);
  for (guint i = 0; ids[i] != NULL; i++)
    {
      if (catalogue != NULL && catalogue_find (catalogue, ids[i]) != NULL)
        continue;
      g_autoptr (AppState) state = apps_get_state (apps, ids[i], NULL);
      g_autoptr (AppManifest) manifest = state != NULL ? apps_get_manifest (apps, state, NULL) : NULL;
      if (manifest == NULL)
        continue;
      g_autofree char *icon = apps_get_icon (apps, state, manifest);
      add_app (json, manifest, state, manifest->version, icon, 0, "");
    }
  json_builder_end_array (json);
  json_builder_end_object (json);
  g_autoptr (JsonNode) root = json_builder_get_root (json);
  g_autofree char *text = json_to_string (root, FALSE);
  g_print ("%s\n", text);
}

/* Installs a file, or an app of the catalogue by its ID. */
static gboolean
install (Apps *apps, const char *what, gboolean update_only, gboolean yes, GError **error)
{
  if (g_file_test (what, G_FILE_TEST_EXISTS) || !app_id_is_valid (what))
    return apps_install (apps, what, update_only, ask, GINT_TO_POINTER (yes), error);
  g_autoptr (GPtrArray) catalogue = catalogue_refresh (apps, error) ? catalogue_load (apps, error) : NULL;
  if (catalogue == NULL)
    return FALSE;
  const CatalogueApp *app = catalogue_find (catalogue, what);
  if (app == NULL)
    {
      g_set_error (error, APP_ERROR, 0, "there is no file and no app in the catalogue called %s", what);
      return FALSE;
    }
  g_autofree char *package = catalogue_download (app, error);
  const gboolean good = package != NULL && apps_install (apps, package, update_only, ask, GINT_TO_POINTER (yes), error);
  if (package != NULL)
    app_remove (package, NULL);
  return good;
}

static gboolean
build (Apps *apps, const char *folder, GError **error)
{
  g_autoptr (AppManifest) manifest = NULL;
  g_autofree char *package = author_build (apps, folder, &manifest, error);
  if (package == NULL)
    return FALSE;
  print_manifest (manifest);
  g_autoptr (GError) unfit = NULL;
  if (!app_manifest_fits (manifest, apps->root, &unfit))
    g_print ("It is not for this computer: %s\n", unfit->message);
  g_print ("Made %s\n", package);
  return TRUE;
}

int
main (int argc, char **argv)
{
  setlocale (LC_ALL, "");
  /* The names in an app are UTF-8, which libarchive takes from the locale. */
  if (!g_str_equal (nl_langinfo (CODESET), "UTF-8"))
    setlocale (LC_CTYPE, "C.UTF-8");
  const char *command = argc > 1 ? argv[1] : "";
  if (g_str_equal (command, "--help") || g_str_equal (command, "help"))
    {
      g_print ("%s", usage);
      return 0;
    }
  if (g_str_equal (command, "--version"))
    {
      g_print ("mfruit-app %s\n", APPS_VERSION);
      return 0;
    }
  if (geteuid () == 0
#ifdef APP_TESTING
      && g_getenv ("MFRUIT_APP_ROOT") == NULL
#endif
  )
    {
      g_printerr ("mfruit-app: apps belong to a person: run it as yourself, without sudo\n");
      return 1;
    }
  g_autoptr (Apps) apps = apps_new ();
  if (g_str_equal (command, "run") && argc > 2)
    return apps_run (apps, argv[2], argv + 3);

  g_autoptr (GError) error = NULL;
  if (g_str_equal (command, "try") && argc > 2)
    {
      author_try (apps, argv[2], argv + 3, &error);
      g_printerr ("mfruit-app: %s\n", error->message);
      return 1;
    }
  if (g_str_equal (command, "new") && argc == 4)
    {
      g_autofree char *folder = author_new (argv[2], argv[3], &error);
      if (folder == NULL)
        {
          g_printerr ("mfruit-app: %s\n", error->message);
          return 1;
        }
      g_print ("Made the folder %s. To start the app in it: mfruit-app try %s\n", folder, folder);
      return 0;
    }

  if (g_str_equal (command, "publish") && argc == 4)
    {
      g_autofree char *next = author_publish (apps, argv[2], argv[3], &error);
      if (next == NULL)
        {
          g_printerr ("mfruit-app: %s\n", error->message);
          return 1;
        }
      g_print ("%s", next);
      return 0;
    }

  const char *option = argc == 4 ? argv[2] : NULL;
  const char *what = argc == 3 || argc == 4 ? argv[argc - 1] : NULL;
  const gboolean yes = g_strcmp0 (option, "--yes") == 0;
  const gboolean with_data = g_strcmp0 (option, "--delete-data") == 0;
  gboolean good;
  if (what != NULL && what[0] == '-')
    what = NULL;
  if (g_str_equal (command, "list") && argc == 2)
    {
      list (apps);
      return 0;
    }
  gboolean json = FALSE, offline = FALSE, known = TRUE;
  for (int i = 2; i < argc && g_str_equal (command, "available"); i++)
    {
      json |= g_str_equal (argv[i], "--json");
      offline |= g_str_equal (argv[i], "--offline");
      known &= g_str_equal (argv[i], "--json") || g_str_equal (argv[i], "--offline");
    }
  if (g_str_equal (command, "available") && known && json)
    {
      available_json (apps, offline);
      return 0;
    }
  if (g_str_equal (command, "available") && known)
    good = available (apps, offline, &error);
  else if (what != NULL && (g_str_equal (command, "install") || g_str_equal (command, "update")) && (option == NULL || yes))
    {
      good = install (apps, what, g_str_equal (command, "update"), yes, &error);
      if (good)
        g_print ("Installed. It is on the home screen.\n");
    }
  else if (what != NULL && g_str_equal (command, "rollback") && option == NULL)
    {
      good = apps_roll_back (apps, what, &error);
      if (good)
        good = info (apps, what, &error);
    }
  else if (what != NULL && g_str_equal (command, "uninstall") && (option == NULL || with_data))
    {
      g_autofree char *data = apps_get_data (apps, what);
      good = apps_uninstall (apps, what, with_data, &error);
      if (good && g_file_test (data, G_FILE_TEST_EXISTS))
        g_print ("Uninstalled. Its data stays in %s\nTo delete it: mfruit-app uninstall --delete-data %s\n", data, what);
      else if (good)
        g_print ("Uninstalled.\n");
    }
  else if (what != NULL && g_str_equal (command, "info") && option == NULL)
    good = info (apps, what, &error);
  else if (what != NULL && g_str_equal (command, "check") && option == NULL)
    good = check (apps, what, FALSE, &error);
  else if (what != NULL && g_str_equal (command, "manifest") && option == NULL)
    good = check (apps, what, TRUE, &error);
  else if (what != NULL && g_str_equal (command, "build") && option == NULL)
    good = build (apps, what, &error);
  else
    {
      g_printerr ("%s", usage);
      return 2;
    }
  if (!good)
    g_printerr ("mfruit-app: %s\n", error != NULL ? error->message : "it did not work");
  return good ? 0 : 1;
}
