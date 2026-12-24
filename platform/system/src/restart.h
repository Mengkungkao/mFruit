/* RestartNeeded: the settings that take effect after a restart and were
 * changed since the computer started, each with the value it started
 * with, so that a setting changed back is no longer listed. Kept in a key
 * file in /run, which the restart empties, so that it outlives the service,
 * which D-Bus starts again when it is next called:
 *
 *   [started-with]
 *   i2c=false
 *   hostname='raspberrypi'
 */
#pragma once

#include <glib.h>

G_BEGIN_DECLS

typedef struct SystemRestart SystemRestart;

/* The list kept in path, read now; none if there is no file. */
SystemRestart *system_restart_new (const char *path);
void system_restart_free (SystemRestart *restart);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (SystemRestart, system_restart_free)

/* Notes that name changed from before to after, and keeps the list.
 * Returns whether the list changed. */
gboolean system_restart_note (SystemRestart *restart, const char *name, GVariant *before, GVariant *after);
/* Whether name is listed. */
gboolean system_restart_needs (SystemRestart *restart, const char *name);
/* The names listed, sorted. */
GStrv system_restart_names (SystemRestart *restart);

G_END_DECLS
