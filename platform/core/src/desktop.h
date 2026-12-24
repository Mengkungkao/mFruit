/* The installed apps, from their desktop files.
 *
 * The rules are the freedesktop.org Desktop Entry Specification's, read as
 * the shell reads them (desktop/shell/src/apps.cpp), so that both know the
 * same apps by the same IDs:
 *
 * - The folders, in order: $XDG_DATA_HOME/applications; mFruit OS's own,
 *   /usr/share/mfruitos/applications ($MFRUIT_OS_APPLICATIONS in tests);
 *   then applications/ in each of $XDG_DATA_DIRS.
 * - A desktop file ID is the file's path under applications/ with '/' as
 *   '-'.
 * - The first file with an ID wins. If it is Hidden, or not an app, the ID
 *   has no app: that is how mFruit OS and the person hide a system entry.
 * - An app is installed when its TryExec program is there, and is meant for
 *   this desktop unless OnlyShowIn leaves out, or NotShowIn names, every
 *   one of the desktops in $XDG_CURRENT_DESKTOP.
 * - NoDisplay apps are installed but are not shown among the apps.
 */
#pragma once

#include <glib.h>

G_BEGIN_DECLS

#define CORE_DESKTOP_SUFFIX ".desktop"
#define CORE_OS_APPLICATIONS "/usr/share/mfruitos/applications"

#define CORE_DESKTOP_ERROR (core_desktop_error_quark ())
GQuark core_desktop_error_quark (void);

typedef enum {
  /* A file or URL that the app cannot open, or that is not a URL. */
  CORE_DESKTOP_ERROR_INVALID_URI,
  /* An Exec line that gives no command. */
  CORE_DESKTOP_ERROR_NO_COMMAND,
} CoreDesktopError;

/* One desktop file. Reference counted: a launch keeps the entry it starts
 * while the folders are read again. */
typedef struct {
  char *id;                 /* the desktop file ID, with ".desktop" */
  char *path;
  char *name;
  char *generic_name;
  char *comment;
  char *icon;
  char *exec;
  char *try_exec;
  char *working_directory;  /* Path */
  char *startup_wm_class;
  GStrv keywords;
  GStrv categories;
  GStrv only_show_in;
  GStrv not_show_in;
  gboolean terminal;
  gboolean no_display;
  gboolean hidden;
  gboolean application;
} CoreDesktopEntry;

CoreDesktopEntry *core_desktop_entry_new (const char *id, const char *path);
CoreDesktopEntry *core_desktop_entry_ref (CoreDesktopEntry *entry);
void core_desktop_entry_unref (CoreDesktopEntry *entry);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (CoreDesktopEntry, core_desktop_entry_unref)

char *core_without_suffix (const char *app_id);
char *core_with_suffix (const char *app_id);

/* The folders that hold desktop files, the one that wins first, from the
 * environment envp (as g_get_environ() gives it). */
GStrv core_application_dirs (const char * const *envp);

/* The escapes of a string value: \s, \n, \t, \r and \\; any other
 * backslash stays. */
char *core_unescape (const char *value);
/* A list value: items end with ';', and \; is a ';' in an item. Empty
 * items are left out. */
GStrv core_split_list (const char *value);

/* The desktop file at path. Values are read as the shell reads them: an
 * escape the specification does not know, such as \" in Exec, is kept as it
 * is (GKeyFile's own getters would give no value at all), and a translated
 * value is the one for the first of languages that has one (NULL: GLib's
 * list, from $LANGUAGE, $LC_ALL, $LC_MESSAGES and $LANG). NULL with error
 * if it is no key file. */
CoreDesktopEntry *core_read_entry (const char *path, const char *app_id, const char * const *languages,
                                   GError **error);

/* Every app in dirs by desktop file ID (char * -> CoreDesktopEntry *),
 * Hidden ones and IDs that are not apps left out. */
GHashTable *core_scan (const char * const *dirs);

gboolean core_entry_installed (const CoreDesktopEntry *entry);
gboolean core_entry_shows_in (const CoreDesktopEntry *entry, const char * const *desktops);

/* The installed apps, read again with core_apps_scan(). */
typedef struct {
  GStrv dirs;
  GStrv desktops;
  GHashTable *entries;  /* desktop file ID -> CoreDesktopEntry * */
} CoreApps;

CoreApps *core_apps_new (const char * const *envp);
void core_apps_free (CoreApps *apps);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (CoreApps, core_apps_free)
void core_apps_scan (CoreApps *apps);
/* The installed app with this ID, with or without ".desktop"; NULL if
 * there is none. The entry is the apps' until the next scan. */
CoreDesktopEntry *core_apps_find (CoreApps *apps, const char *app_id);
/* The IDs of every installed app, NoDisplay ones too: a set of strings. */
GHashTable *core_apps_known (CoreApps *apps);
/* The apps a person sees, by name: CoreDesktopEntry * the apps keep. */
GPtrArray *core_apps_shown (CoreApps *apps);
/* The folders to watch for desktop files: every folder of the list, there
 * or not, and the folders in them. */
GStrv core_apps_watched_dirs (CoreApps *apps);

/* Exec's arguments, by the specification's quoting rule: spaces separate
 * arguments outside double quotes; inside, a backslash keeps the next
 * character as it is. (The escapes every string value has are undone
 * first.) */
GStrv core_split_exec (const char *line);

/* The command lines that start the app with these files or URLs (absolute
 * paths or URIs; NULL for none): one, or one for each when its Exec takes a
 * single file or URL. A GPtrArray of GStrv. NULL with
 * CORE_DESKTOP_ERROR_INVALID_URI for a URI the app cannot take, or
 * CORE_DESKTOP_ERROR_NO_COMMAND for an Exec with no command. */
GPtrArray *core_commands (const CoreDesktopEntry *entry, const char * const *uris, GError **error);

/* The folder to start the app in: its Path if that is a folder, else
 * home. */
char *core_working_directory (const CoreDesktopEntry *entry, const char *home);

G_END_DECLS
