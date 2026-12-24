/* Starting apps, and knowing which run.
 *
 * With a systemd user manager on the session bus, as in the mFruit OS
 * session, an app starts as a transient service of its own
 * (app-mfruit-<ID>@<random>.service in app.slice, Type=exec,
 * ExitType=cgroup): systemd starts it with its own environment, which
 * labwc keeps up to date, so the app finds the screen even when
 * mfruitos-core started before the desktop did; the app is not
 * mfruitos-core's child; its output goes to the journal under its own
 * unit; and the start fails cleanly when its program cannot run.
 *
 * Which apps run comes from systemd too: an app runs while a unit named
 * for it by systemd's convention (see units.h) is active, whoever started
 * it. systemd announces units coming and going and changing state, so
 * nothing is polled.
 *
 * Without systemd (a container), an app is started directly, and the apps
 * started that way run until their process ends.
 */
#pragma once

#include <gio/gio.h>

#include "desktop.h"

G_BEGIN_DECLS

typedef struct CoreLauncher CoreLauncher;

/* Called when the units or the processes that run may have changed. */
typedef void (*CoreRunningChanged) (gpointer user_data);
/* Called once a launch has ended: with the first command's process ID, or
 * with error (pid 0) if a command could not start. */
typedef void (*CoreLaunchDone) (guint32 pid, const char *error, gpointer user_data);

CoreLauncher *core_launcher_new (GDBusConnection *bus, CoreRunningChanged changed, gpointer changed_data);
void core_launcher_free (CoreLauncher *launcher);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (CoreLauncher, core_launcher_free)

/* Whether apps start as systemd services. */
gboolean core_launcher_uses_systemd (CoreLauncher *launcher);
/* The desktop file IDs of the apps that run, of those in known (a set of
 * strings), sorted. */
GStrv core_launcher_running (CoreLauncher *launcher, GHashTable *known);

/* Starts each command line (a GPtrArray of GStrv) for the app, in
 * directory, with environment ("NAME=value" strings, or NULL) added. */
void core_launcher_launch (CoreLauncher *launcher, CoreDesktopEntry *entry, GPtrArray *commands,
                           const char *directory, const char * const *environment, CoreLaunchDone done,
                           gpointer user_data);

G_END_DECLS
