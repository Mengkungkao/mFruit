/* mfruit-app: installs, updates, rolls back and removes the person's mFruit OS
 * apps, and starts them. */
#include "apps.h"
#include "files.h"

#include <locale.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char usage[] =
    "Usage: mfruit-app COMMAND\n"
    "\n"
    "  install [--yes] FILE           install an app, or update it\n"
    "  update [--yes] FILE            update an app that is installed\n"
    "  rollback ID                    use the version before again, with today's data\n"
    "  uninstall [--delete-data] ID   remove an app; its data stays unless you say so\n"
    "  list                           the installed apps\n"
    "  info ID                        what an app says about itself, and where it is\n"
    "  run ID [ARGUMENT...]           start an app\n"
    "  check FILE                     whether a file is an app for this computer\n"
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
check (Apps *apps, const char *package, GError **error)
{
  g_autofree char *folder = g_dir_make_tmp ("mfruit-app-XXXXXX", error);
  if (folder == NULL)
    return FALSE;
  g_autoptr (AppManifest) manifest = app_unpack (package, folder, error) ? app_manifest_load (folder, error) : NULL;
  const gboolean good = manifest != NULL && app_manifest_fits (manifest, apps->root, error);
  if (good)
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

int
main (int argc, char **argv)
{
  setlocale (LC_ALL, "");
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

  const char *option = argc == 4 ? argv[2] : NULL;
  const char *what = argc == 3 || argc == 4 ? argv[argc - 1] : NULL;
  const gboolean yes = g_strcmp0 (option, "--yes") == 0;
  const gboolean with_data = g_strcmp0 (option, "--delete-data") == 0;
  g_autoptr (GError) error = NULL;
  gboolean good;
  if (what != NULL && what[0] == '-')
    what = NULL;
  if (g_str_equal (command, "list") && argc == 2)
    {
      list (apps);
      return 0;
    }
  if (what != NULL && (g_str_equal (command, "install") || g_str_equal (command, "update")) && (option == NULL || yes))
    {
      good = apps_install (apps, what, g_str_equal (command, "update"), ask, GINT_TO_POINTER (yes), &error);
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
    good = check (apps, what, &error);
  else
    {
      g_printerr ("%s", usage);
      return 2;
    }
  if (!good)
    g_printerr ("mfruit-app: %s\n", error != NULL ? error->message : "it did not work");
  return good ? 0 : 1;
}
