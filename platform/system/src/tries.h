/* Wrong passcodes and passwords in a row, at the login screen and the lock
 * screen, and how long the next try has to wait:
 *
 *   1 to 3     4       5       6        7      8 and more
 *   nothing    1 min   5 min   10 min   1 h    2 h
 *
 * The folder (/var/lib/mfruitos-passcode) has for each person, by number,
 *
 *   1000.tries, 1000.password-tries    how many there were, for root only
 *   1000.wait, 1000.password-wait      until when the next one waits, for the
 *                                      login screen and the lock screen to show
 *
 * A try is counted before it is checked, and on the disk, so that pulling the
 * plug does not win one. A Raspberry Pi has no clock that runs without power:
 * a wait is measured by how long the computer has been on, and starts again
 * when it was turned off meanwhile.
 *
 * The same wrong one twice in a row counts once. What it was is kept in memory
 * only (/run/mfruitos-passcode), as a keyed hash that only root reads. */
#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

#define SYSTEM_TRIES_FOLDER "/var/lib/mfruitos-passcode"
#define SYSTEM_TRIES_MEMORY "/run/mfruitos-passcode"

typedef enum {
  SYSTEM_TRIES_PASSCODE,
  SYSTEM_TRIES_PASSWORD,
} SystemTriesKind;

/* Where they are kept, and when it is. */
typedef struct {
  const char *folder;
  const char *memory;
  char start[40]; /* this start of the computer: the kernel's boot_id */
  gint64 now;     /* the seconds since then */
} SystemTries;

/* For this start and this moment. */
void system_tries_init (SystemTries *tries, const char *folder, const char *memory);

/* The seconds to wait after so many wrong ones. */
guint system_tries_wait (guint count);
/* How many there were: unreadable says what one that cannot be read means. */
guint system_tries_count (const SystemTries *tries, guint uid, SystemTriesKind kind, guint unreadable);
/* The seconds still to wait, or 0. */
gint64 system_tries_left (const SystemTries *tries, guint uid, SystemTriesKind kind);
/* There are so many now, and the next one waits for that, except where
 * waits is FALSE. */
gboolean system_tries_keep (const SystemTries *tries, guint uid, SystemTriesKind kind, guint count, gboolean waits,
                            GError **error);
/* Whether secret is what was wrong last, and that it is now. */
gboolean system_tries_same (const SystemTries *tries, guint uid, SystemTriesKind kind, const char *secret);
void system_tries_remember (const SystemTries *tries, guint uid, SystemTriesKind kind, const char *secret);
/* A right one: everything is forgotten, for the passcode and the password. */
gboolean system_tries_forget (const SystemTries *tries, guint uid, GError **error);

/* Takes the waits away that are over, so that turning the computer off does
 * not start them again, and has those of an earlier start end in this one.
 * The seconds until the next one is over, or -1 when there is none. */
gint64 system_tries_serve (const SystemTries *tries);

/* Files of the folder, which passcode.c has too. */
char *system_tries_file (const char *folder, guint uid, const char *ending);
/* One at a time, among all the programs that use the folder; closing the
 * file lets go. -1 when that fails. */
int system_tries_lock (const char *folder, GError **error);
gboolean system_tries_write (const char *path, const char *text, int mode, GError **error);
gboolean system_tries_delete (const char *path, GError **error);
/* FALSE, with what errno says. */
gboolean system_tries_failed (GError **error, const char *what, const char *path);

G_END_DECLS
