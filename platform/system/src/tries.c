#include "tries.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <glib/gstdio.h>

#define MINUTE 60
#define HOUR (60 * MINUTE)
#define KEY_SIZE 32

static const guint WAITS[] = { 0, 0, 0, 0, 1 * MINUTE, 5 * MINUTE, 10 * MINUTE, 1 * HOUR, 2 * HOUR };

/* By SystemTriesKind: the files in the folder, and the one in memory. */
static const char * const COUNTS[] = { ".tries", ".password-tries" };
static const char * const WAITING[] = { ".wait", ".password-wait" };
static const char * const LAST[] = { ".passcode", ".password" };

/* Files ------------------------------------------------------------------------------- */

char *
system_tries_file (const char *folder, guint uid, const char *ending)
{
  return g_strdup_printf ("%s/%u%s", folder, uid, ending);
}

gboolean
system_tries_failed (GError **error, const char *what, const char *path)
{
  int why = errno;
  g_set_error (error, G_IO_ERROR, g_io_error_from_errno (why), "cannot %s %s: %s", what, path, g_strerror (why));
  return FALSE;
}

int
system_tries_lock (const char *folder, GError **error)
{
  g_autofree char *path = g_build_filename (folder, "lock", NULL);
  int fd = open (path, O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
  if (fd < 0)
    {
      system_tries_failed (error, "open", path);
      return -1;
    }
  int result;
  do
    result = flock (fd, LOCK_EX);
  while (result != 0 && errno == EINTR);
  if (result != 0)
    {
      system_tries_failed (error, "lock", path);
      close (fd);
      return -1;
    }
  return fd;
}

gboolean
system_tries_write (const char *path, const char *text, int mode, GError **error)
{
  return g_file_set_contents_full (path, text, -1, G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, mode,
                                   error);
}

gboolean
system_tries_delete (const char *path, GError **error)
{
  return g_unlink (path) == 0 || errno == ENOENT || system_tries_failed (error, "delete", path);
}

/* Waits --------------------------------------------------------------------------------- */

void
system_tries_init (SystemTries *tries, const char *folder, const char *memory)
{
  memset (tries, 0, sizeof *tries);
  tries->folder = folder;
  tries->memory = memory;
  g_autofree char *start = NULL;
  if (g_file_get_contents ("/proc/sys/kernel/random/boot_id", &start, NULL, NULL))
    g_strlcpy (tries->start, g_strchomp (start), sizeof tries->start);
  struct timespec now = { 0 };
  clock_gettime (CLOCK_BOOTTIME, &now);
  tries->now = now.tv_sec;
}

guint
system_tries_wait (guint count)
{
  return WAITS[MIN (count, G_N_ELEMENTS (WAITS) - 1)];
}

/* The seconds still to wait by the file at path, which says at which start of
 * the computer it was written, when it ends, and how long it takes. */
static gint64
read_left (const SystemTries *tries, const char *path)
{
  g_autofree char *text = NULL;
  if (!g_file_get_contents (path, &text, NULL, NULL))
    return 0;
  char start[40];
  gint64 end, takes;
  if (sscanf (text, "%39s %" G_GINT64_FORMAT " %" G_GINT64_FORMAT, start, &end, &takes) != 3 || takes <= 0)
    return 0;
  /* At another start it began when the computer did. */
  gint64 left = g_str_equal (start, tries->start) ? end - tries->now : takes - tries->now;
  return CLAMP (left, 0, takes);
}

gint64
system_tries_left (const SystemTries *tries, guint uid, SystemTriesKind kind)
{
  g_autofree char *path = system_tries_file (tries->folder, uid, WAITING[kind]);
  return read_left (tries, path);
}

guint
system_tries_count (const SystemTries *tries, guint uid, SystemTriesKind kind, guint unreadable)
{
  g_autofree char *path = system_tries_file (tries->folder, uid, COUNTS[kind]);
  g_autofree char *text = NULL;
  guint64 count;
  if (!g_file_get_contents (path, &text, NULL, NULL))
    return 0;
  return g_ascii_string_to_unsigned (g_strchomp (text), 10, 0, G_MAXINT, &count, NULL) ? (guint) count : unreadable;
}

gboolean
system_tries_keep (const SystemTries *tries, guint uid, SystemTriesKind kind, guint count, gboolean waits,
                   GError **error)
{
  g_autofree char *counted = system_tries_file (tries->folder, uid, COUNTS[kind]);
  g_autofree char *number = g_strdup_printf ("%u\n", count);
  if (!system_tries_write (counted, number, 0600, error))
    return FALSE;
  g_autofree char *waiting = system_tries_file (tries->folder, uid, WAITING[kind]);
  guint takes = waits ? system_tries_wait (count) : 0;
  if (takes == 0)
    return system_tries_delete (waiting, error);
  g_autofree char *until = g_strdup_printf ("%s %" G_GINT64_FORMAT " %u\n", tries->start, tries->now + takes, takes);
  return system_tries_write (waiting, until, 0644, error);
}

/* What was wrong last ------------------------------------------------------------------- */

/* What stands for secret in memory; NULL when there is no key to make it with. */
static char *
mark_of (const SystemTries *tries, const char *secret)
{
  if (g_mkdir_with_parents (tries->memory, 0700) != 0)
    return NULL;
  g_autofree char *path = g_build_filename (tries->memory, "key", NULL);
  g_autofree char *key = NULL;
  gsize length = 0;
  if (!g_file_get_contents (path, &key, &length, NULL) || length != KEY_SIZE)
    {
      g_free (key);
      key = g_malloc (KEY_SIZE);
      if (getrandom (key, KEY_SIZE, 0) != KEY_SIZE
          || !g_file_set_contents_full (path, key, KEY_SIZE, G_FILE_SET_CONTENTS_CONSISTENT, 0600, NULL))
        return NULL;
    }
  return g_compute_hmac_for_string (G_CHECKSUM_SHA256, (const guchar *) key, KEY_SIZE, secret, -1);
}

gboolean
system_tries_same (const SystemTries *tries, guint uid, SystemTriesKind kind, const char *secret)
{
  g_autofree char *path = system_tries_file (tries->memory, uid, LAST[kind]);
  g_autofree char *last = NULL;
  if (!g_file_get_contents (path, &last, NULL, NULL))
    return FALSE;
  g_autofree char *mark = mark_of (tries, secret);
  return mark != NULL && g_str_equal (last, mark);
}

void
system_tries_remember (const SystemTries *tries, guint uid, SystemTriesKind kind, const char *secret)
{
  g_autofree char *path = system_tries_file (tries->memory, uid, LAST[kind]);
  g_autofree char *mark = mark_of (tries, secret);
  /* Without it, the same one counts again. */
  if (mark == NULL || !g_file_set_contents_full (path, mark, -1, G_FILE_SET_CONTENTS_CONSISTENT, 0600, NULL))
    g_unlink (path);
}

gboolean
system_tries_forget (const SystemTries *tries, guint uid, GError **error)
{
  gboolean done = TRUE;
  for (guint kind = 0; kind < G_N_ELEMENTS (COUNTS); kind++)
    {
      g_autofree char *last = system_tries_file (tries->memory, uid, LAST[kind]);
      g_unlink (last);
      g_autofree char *count = system_tries_file (tries->folder, uid, COUNTS[kind]);
      g_autofree char *waiting = system_tries_file (tries->folder, uid, WAITING[kind]);
      /* All of them, and the first error. */
      done = system_tries_delete (waiting, done ? error : NULL) && done;
      done = system_tries_delete (count, done ? error : NULL) && done;
    }
  return done;
}

/* Waits that are over --------------------------------------------------------------------- */

gint64
system_tries_serve (const SystemTries *tries)
{
  g_autoptr (GDir) dir = g_dir_open (tries->folder, 0, NULL);
  if (dir == NULL)
    return -1;
  gint64 next = -1;
  int lock = system_tries_lock (tries->folder, NULL);
  const char *name;
  while ((name = g_dir_read_name (dir)) != NULL)
    {
      if (!g_str_has_suffix (name, WAITING[SYSTEM_TRIES_PASSCODE])
          && !g_str_has_suffix (name, WAITING[SYSTEM_TRIES_PASSWORD]))
        continue;
      g_autofree char *path = g_build_filename (tries->folder, name, NULL);
      gint64 left = read_left (tries, path);
      if (left == 0 && system_tries_delete (path, NULL))
        continue;
      next = next < 0 ? left : MIN (next, left);
      g_autofree char *text = NULL;
      char start[40];
      gint64 end, takes;
      /* A card that cannot be written to: it is measured the same way. */
      if (left > 0 && g_file_get_contents (path, &text, NULL, NULL)
          && sscanf (text, "%39s %" G_GINT64_FORMAT " %" G_GINT64_FORMAT, start, &end, &takes) == 3
          && !g_str_equal (start, tries->start))
        {
          g_autofree char *until = g_strdup_printf ("%s %" G_GINT64_FORMAT " %" G_GINT64_FORMAT "\n", tries->start,
                                                    tries->now + left, takes);
          system_tries_write (path, until, 0644, NULL);
        }
    }
  if (lock >= 0)
    close (lock);
  return next;
}
