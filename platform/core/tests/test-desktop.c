/* Desktop files: the folders, the rules, Exec. */

#include "desktop.h"
#include "helpers.h"

#include <glib/gstdio.h>

#include <unistd.h>

/* The person's, mFruit OS's and two system folders, and the environment
 * that names them. */
typedef struct {
  char *root;
  GStrv env;
  char *person, *os, *local, *usr;
} Folders;

static void
folders_set_up (Folders *f, gconstpointer data)
{
  f->root = make_tmp ();
  g_autofree char *home = g_build_filename (f->root, "home", NULL);
  g_autofree char *data_home = g_build_filename (home, "data", NULL);
  g_autofree char *local = g_build_filename (f->root, "local", NULL);
  g_autofree char *usr = g_build_filename (f->root, "usr", NULL);
  g_autofree char *data_dirs = g_strdup_printf ("%s:%s", local, usr);
  f->os = g_build_filename (f->root, "os", NULL);
  f->person = g_build_filename (data_home, "applications", NULL);
  f->local = g_build_filename (local, "applications", NULL);
  f->usr = g_build_filename (usr, "applications", NULL);
  f->env = g_environ_setenv (NULL, "HOME", home, TRUE);
  f->env = g_environ_setenv (f->env, "XDG_DATA_HOME", data_home, TRUE);
  f->env = g_environ_setenv (f->env, "MFRUIT_OS_APPLICATIONS", f->os, TRUE);
  f->env = g_environ_setenv (f->env, "XDG_DATA_DIRS", data_dirs, TRUE);
  f->env = g_environ_setenv (f->env, "XDG_CURRENT_DESKTOP", "mFruit:wlroots", TRUE);
}

static void
folders_tear_down (Folders *f, gconstpointer data)
{
  remove_tree (f->root);
  g_free (f->root);
  g_strfreev (f->env);
  g_free (f->person);
  g_free (f->os);
  g_free (f->local);
  g_free (f->usr);
}

static void
add_app (const char *folder, const char *name, const char *body, const char *app_name)
{
  g_free (app_file (folder, name, body, app_name));
}

static void
test_folders_in_the_shells_order (Folders *f, gconstpointer data)
{
  g_auto (GStrv) dirs = core_application_dirs ((const char * const *) f->env);
  const char *expected[] = { f->person, f->os, f->local, f->usr, NULL };
  g_assert_cmpstrv (dirs, expected);

  /* The defaults of the base directory specification; relative paths are
   * not used. */
  const char *env[] = { "HOME=/home/p", "XDG_DATA_HOME=rel", "XDG_DATA_DIRS=x:/opt", NULL };
  g_auto (GStrv) defaults = core_application_dirs (env);
  const char *expected_defaults[] = { "/home/p/.local/share/applications", CORE_OS_APPLICATIONS,
                                      "/opt/applications", NULL };
  g_assert_cmpstrv (defaults, expected_defaults);
  const char *home_only[] = { "HOME=/home/p", NULL };
  g_auto (GStrv) system = core_application_dirs (home_only);
  g_assert_cmpstr (system[2], ==, "/usr/local/share/applications");
  g_assert_cmpstr (system[3], ==, "/usr/share/applications");
  g_assert_null (system[4]);
}

static void
test_the_first_file_wins_and_hidden_hides (Folders *f, gconstpointer data)
{
  add_app (f->usr, "org.example.Mine.desktop", NULL, "System copy");
  add_app (f->person, "org.example.Mine.desktop", NULL, "My copy");
  /* mFruit OS hides a system entry with a Hidden copy; the person's own
   * copy still wins over mFruit OS's. */
  add_app (f->usr, "pcmanfm-desktop-pref.desktop", NULL, NULL);
  add_app (f->os, "pcmanfm-desktop-pref.desktop", "Hidden=true\n", NULL);
  add_app (f->usr, "org.example.Back.desktop", NULL, "System");
  add_app (f->os, "org.example.Back.desktop", "Hidden=true\n", NULL);
  add_app (f->person, "org.example.Back.desktop", NULL, "Brought back");
  /* An entry that is not an app hides one too; a file that is no key file
   * does not. */
  add_app (f->usr, "org.example.Link.desktop", NULL, NULL);
  g_autofree char *link = g_build_filename (f->local, "org.example.Link.desktop", NULL);
  write_file (link, "[Desktop Entry]\nType=Link\nName=L\nURL=x\n");
  add_app (f->usr, "org.example.Broken.desktop", NULL, NULL);
  g_autofree char *broken = g_build_filename (f->local, "org.example.Broken.desktop", NULL);
  write_file (broken, "not a key file\n");
  /* A folder in applications/ makes the ID: kde4/konsole.desktop is
   * kde4-konsole.desktop. */
  g_autofree char *kde4 = g_build_filename (f->usr, "kde4", NULL);
  add_app (kde4, "konsole.desktop", NULL, NULL);
  g_autofree char *readme = g_build_filename (f->usr, "README", NULL);
  write_file (readme, "not a desktop file\n");

  g_autoptr (CoreApps) apps = core_apps_new ((const char * const *) f->env);
  g_autofree char *ids = keys_of (apps->entries);
  g_assert_cmpstr (ids, ==,
                   "kde4-konsole.desktop|org.example.Back.desktop|org.example.Broken.desktop|org.example.Mine.desktop");
  g_assert_cmpstr (core_apps_find (apps, "org.example.Mine.desktop")->name, ==, "My copy");
  g_assert_cmpstr (core_apps_find (apps, "org.example.Back")->name, ==, "Brought back");
  g_assert_null (core_apps_find (apps, "pcmanfm-desktop-pref.desktop"));
}

static void
test_folders_linked_in_a_loop (Folders *f, gconstpointer data)
{
  /* A link back up is read once, not for ever. */
  add_app (f->usr, "a.desktop", NULL, NULL);
  g_autofree char *loop = g_build_filename (f->usr, "loop", NULL);
  g_assert_cmpint (symlink (f->usr, loop), ==, 0);
  g_autoptr (CoreApps) apps = core_apps_new ((const char * const *) f->env);
  g_autofree char *ids = keys_of (apps->entries);
  g_assert_cmpstr (ids, ==, "a.desktop");
  g_auto (GStrv) watched = core_apps_watched_dirs (apps);
  g_assert_cmpuint (g_strv_length (watched), ==, 4);
}

static void
test_installed_and_meant_for_this_desktop (Folders *f, gconstpointer data)
{
  g_autofree char *program = g_build_filename (f->root, "bin", "there", NULL);
  write_file (program, "#!/bin/sh\n");
  g_assert_cmpint (g_chmod (program, 0755), ==, 0);
  g_autofree char *try_program = g_strdup_printf ("TryExec=%s\n", program);
  add_app (f->usr, "a.desktop", try_program, NULL);
  add_app (f->usr, "b.desktop", "TryExec=/nonexistent/program\n", NULL);
  add_app (f->usr, "c.desktop", "TryExec=sh\n", NULL);
  add_app (f->usr, "d.desktop", "TryExec=no-such-program-anywhere\n", NULL);
  add_app (f->usr, "e.desktop", "OnlyShowIn=GNOME;KDE;\n", NULL);
  add_app (f->usr, "f.desktop", "OnlyShowIn=GNOME;mFruit;\n", NULL);
  add_app (f->usr, "g.desktop", "NotShowIn=wlroots;\n", NULL);
  add_app (f->usr, "h.desktop", "NoDisplay=true\n", NULL);
  g_autoptr (CoreApps) apps = core_apps_new ((const char * const *) f->env);
  g_autoptr (GHashTable) known = core_apps_known (apps);
  g_autofree char *ids = keys_of (known);
  g_assert_cmpstr (ids, ==, "a.desktop|c.desktop|f.desktop|h.desktop");
  /* NoDisplay apps are installed but not shown. */
  g_autoptr (GPtrArray) shown = core_apps_shown (apps);
  g_assert_cmpuint (shown->len, ==, 3);
  g_assert_cmpstr (((CoreDesktopEntry *) g_ptr_array_index (shown, 0))->id, ==, "a.desktop");
  g_assert_cmpstr (((CoreDesktopEntry *) g_ptr_array_index (shown, 1))->id, ==, "c.desktop");
  g_assert_cmpstr (((CoreDesktopEntry *) g_ptr_array_index (shown, 2))->id, ==, "f.desktop");
}

static void
test_shown_by_name (Folders *f, gconstpointer data)
{
  add_app (f->usr, "z.desktop", NULL, "Apple");
  add_app (f->usr, "a.desktop", NULL, "banana");
  add_app (f->usr, "m.desktop", NULL, "Cherry");
  add_app (f->usr, "b.desktop", NULL, "Apple");
  g_autoptr (CoreApps) apps = core_apps_new ((const char * const *) f->env);
  g_autoptr (GPtrArray) shown = core_apps_shown (apps);
  const char *expected[] = { "b.desktop", "z.desktop", "a.desktop", "m.desktop" };
  g_assert_cmpuint (shown->len, ==, G_N_ELEMENTS (expected));
  for (guint i = 0; i < shown->len; i++)
    g_assert_cmpstr (((CoreDesktopEntry *) g_ptr_array_index (shown, i))->id, ==, expected[i]);
}

static void
test_entry_fields (Folders *f, gconstpointer data)
{
  g_autofree char *path = app_file (f->usr, "org.example.Full.desktop",
                                    "GenericName=Example\n"
                                    "Comment=An app with every field\n"
                                    "Icon=org.example.Full\n"
                                    "Keywords=one;two\\;three;;\n"
                                    "Categories=Utility;Development;\n"
                                    "Path=/tmp\n"
                                    "Terminal=true\n"
                                    "StartupWMClass=full\n"
                                    "Exec=\"/opt/my app/run\" --name \"%c\" --file %k --pct 100%% %U\n",
                                    "Full");
  const char *languages[] = { "C", NULL };
  g_autoptr (GError) error = NULL;
  g_autoptr (CoreDesktopEntry) e = core_read_entry (path, "org.example.Full.desktop", languages, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (e->name, ==, "Full");
  g_assert_cmpstr (e->generic_name, ==, "Example");
  g_assert_cmpstr (e->comment, ==, "An app with every field");
  g_assert_cmpstr (e->icon, ==, "org.example.Full");
  const char *keywords[] = { "one", "two;three", NULL };
  const char *categories[] = { "Utility", "Development", NULL };
  g_assert_cmpstrv (e->keywords, keywords);
  g_assert_cmpstrv (e->categories, categories);
  g_assert_true (e->terminal);
  g_assert_false (e->no_display);
  g_assert_cmpstr (e->working_directory, ==, "/tmp");
  g_assert_cmpstr (e->startup_wm_class, ==, "full");
  g_autoptr (GPtrArray) commands = core_commands (e, NULL, &error);
  g_assert_no_error (error);
  g_autofree char *lines = lines_of (commands);
  g_autofree char *expected = g_strdup_printf (
    "x-terminal-emulator|-T|Full|-e|/opt/my app/run|--name|Full|--file|%s|--pct|100%%", path);
  g_assert_cmpstr (lines, ==, expected);
}

static void
test_translations (Folders *f, gconstpointer data)
{
  g_autofree char *path = app_file (f->usr, "notes.desktop",
                                    "Name[fr]=Carnet\nName[fr_CA]=Calepin\nKeywords=write;\nKeywords[fr]=écrire;\n",
                                    "Notes");
  const char *french[] = { "fr_FR.UTF-8", "fr_FR", "fr.UTF-8", "fr", "C", NULL };
  const char *canadian[] = { "fr_CA", "fr", "C", NULL };
  const char *german[] = { "de_DE", "de", "C", NULL };
  g_autoptr (CoreDesktopEntry) fr = core_read_entry (path, "notes.desktop", french, NULL);
  g_autoptr (CoreDesktopEntry) ca = core_read_entry (path, "notes.desktop", canadian, NULL);
  g_autoptr (CoreDesktopEntry) de = core_read_entry (path, "notes.desktop", german, NULL);
  g_assert_cmpstr (fr->name, ==, "Carnet");
  g_assert_cmpstr (fr->keywords[0], ==, "écrire");
  g_assert_cmpstr (ca->name, ==, "Calepin");
  g_assert_cmpstr (de->name, ==, "Notes");
  g_assert_cmpstr (de->keywords[0], ==, "write");
}

static void
assert_words (const char *line, guint count, const char *expected)
{
  g_auto (GStrv) words = core_split_exec (line);
  g_assert_cmpuint (g_strv_length (words), ==, count);
  g_autofree char *text = joined (words);
  g_assert_cmpstr (text, ==, expected);
}

static void
assert_unescaped (const char *value, const char *expected)
{
  g_autofree char *text = core_unescape (value);
  g_assert_cmpstr (text, ==, expected);
}

static void
test_exec_quoting (void)
{
  assert_words ("a  \"b c\"  d", 3, "a|b c|d");
  assert_words ("sh -c \"echo \\\"hi\\\" \\$HOME \\\\ \\`x\\`\"", 3, "sh|-c|echo \"hi\" $HOME \\ `x`");
  assert_words ("\"\"", 1, "");
  assert_words ("", 0, "");
  /* In the file, every string value's escapes come first: \\" there is \"
   * for the quoting rule, and an unknown escape such as \" is kept, as the
   * shell keeps it (GKeyFile's own getters would give no Exec at all). */
  assert_unescaped ("sh -c \"echo \\\\\"x\\\\\"\\s\"", "sh -c \"echo \\\"x\\\" \"");
  assert_unescaped ("echo \\\"x\\\"", "echo \\\"x\\\"");
  assert_unescaped ("tab\\tnew\\nend\\", "tab\tnew\nend\\");
}

static CoreDesktopEntry *
entry (const char *exec, const char *icon)
{
  CoreDesktopEntry *e = core_desktop_entry_new ("org.example.App.desktop",
                                                "/usr/share/applications/org.example.App.desktop");
  g_free (e->name);
  e->name = g_strdup ("App");
  g_free (e->exec);
  e->exec = g_strdup (exec);
  if (icon != NULL)
    {
      g_free (e->icon);
      e->icon = g_strdup (icon);
    }
  return e;
}

/* The command lines for exec with uris, as lines_of() gives them. */
static char *
commands_of (const char *exec, const char *icon, const char * const *uris)
{
  g_autoptr (CoreDesktopEntry) e = entry (exec, icon);
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) commands = core_commands (e, uris, &error);
  g_assert_no_error (error);
  return lines_of (commands);
}

#define ASSERT_COMMANDS(exec, icon, uris, expected)                                                    \
  G_STMT_START                                                                                         \
  {                                                                                                    \
    g_autofree char *lines_ = commands_of (exec, icon, uris);                                          \
    g_assert_cmpstr (lines_, ==, expected);                                                            \
  }                                                                                                    \
  G_STMT_END

#define URIS(...) ((const char *const[]) { __VA_ARGS__, NULL })

static void
test_exec_field_codes (void)
{
  ASSERT_COMMANDS ("app %f", "app-icon", NULL, "app");
  ASSERT_COMMANDS ("app %f", "app-icon", URIS ("/tmp/a b"), "app|/tmp/a b");
  /* One file at a time: one command for each. */
  ASSERT_COMMANDS ("app %f", "app-icon", URIS ("/tmp/a", "file:///tmp/b%20c"), "app|/tmp/a\napp|/tmp/b c");
  ASSERT_COMMANDS ("app %F", NULL, URIS ("/tmp/a", "/tmp/b"), "app|/tmp/a|/tmp/b");
  ASSERT_COMMANDS ("app %U --x", NULL, URIS ("/tmp/a", "https://example.com/"),
                   "app|file:///tmp/a|https://example.com/|--x");
  ASSERT_COMMANDS ("app %u", NULL, URIS ("https://a/", "https://b/"), "app|https://a/\napp|https://b/");
  /* Files for an app that takes none are left out; %i is --icon <Icon>, or
   * nothing with no icon; deprecated codes go. */
  ASSERT_COMMANDS ("app %i %d %D %n %N %v %m", NULL, URIS ("/tmp/a"), "app");
  ASSERT_COMMANDS ("app %i %d %m", "pic", NULL, "app|--icon|pic");
  ASSERT_COMMANDS ("app %i", NULL, NULL, "app");
  ASSERT_COMMANDS ("app", NULL, URIS ("/tmp/a"), "app");
  ASSERT_COMMANDS ("app --opt=%x%y", NULL, NULL, "app|--opt=");
}

static void
assert_refused (const char *exec, const char * const *uris, int code, const char *part)
{
  g_autoptr (CoreDesktopEntry) e = entry (exec, NULL);
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) commands = core_commands (e, uris, &error);
  g_assert_null (commands);
  g_assert_error (error, CORE_DESKTOP_ERROR, code);
  if (part != NULL)
    g_assert_nonnull (strstr (error->message, part));
}

static void
test_exec_refuses_what_it_cannot_open (void)
{
  assert_refused ("app %f", URIS ("https://example.com/"), CORE_DESKTOP_ERROR_INVALID_URI, "opens files only");
  assert_refused ("app %F", URIS ("file://elsewhere/tmp/a"), CORE_DESKTOP_ERROR_INVALID_URI, "another computer");
  assert_refused ("app %U", URIS ("relative/file"), CORE_DESKTOP_ERROR_INVALID_URI,
                  "neither a URI nor an absolute path");
  assert_refused ("app %U", URIS (""), CORE_DESKTOP_ERROR_INVALID_URI, NULL);
  assert_refused ("  ", NULL, CORE_DESKTOP_ERROR_NO_COMMAND, "no command");
  assert_refused ("%f", NULL, CORE_DESKTOP_ERROR_NO_COMMAND, "no command");
}

static void
test_working_directory (void)
{
  g_autofree char *tmp = make_tmp ();
  g_autoptr (CoreDesktopEntry) e = entry ("app", NULL);
  g_autofree char *home = core_working_directory (e, "/home/p");
  g_assert_cmpstr (home, ==, "/home/p");
  g_free (e->working_directory);
  e->working_directory = g_strdup (tmp);
  g_autofree char *path = core_working_directory (e, "/home/p");
  g_assert_cmpstr (path, ==, tmp);
  g_free (e->working_directory);
  e->working_directory = g_strdup ("/nonexistent");
  g_autofree char *missing = core_working_directory (e, "/home/p");
  g_assert_cmpstr (missing, ==, "/home/p");
  remove_tree (tmp);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
#define FOLDERS_TEST(name, fn) g_test_add (name, Folders, NULL, folders_set_up, fn, folders_tear_down)
  FOLDERS_TEST ("/desktop/folders-in-the-shells-order", test_folders_in_the_shells_order);
  FOLDERS_TEST ("/desktop/first-file-wins-and-hidden-hides", test_the_first_file_wins_and_hidden_hides);
  FOLDERS_TEST ("/desktop/folders-linked-in-a-loop", test_folders_linked_in_a_loop);
  FOLDERS_TEST ("/desktop/installed-and-meant-for-this-desktop", test_installed_and_meant_for_this_desktop);
  FOLDERS_TEST ("/desktop/shown-by-name", test_shown_by_name);
  FOLDERS_TEST ("/desktop/entry-fields", test_entry_fields);
  FOLDERS_TEST ("/desktop/translations", test_translations);
  g_test_add_func ("/desktop/exec-quoting", test_exec_quoting);
  g_test_add_func ("/desktop/exec-field-codes", test_exec_field_codes);
  g_test_add_func ("/desktop/exec-refuses-what-it-cannot-open", test_exec_refuses_what_it_cannot_open);
  g_test_add_func ("/desktop/working-directory", test_working_directory);
  return g_test_run ();
}
