/* mfruitos-screens: a screen on HDMI that is connected and does not say what
 * it is, asked again and then set up again, and a port that is forced on, let
 * go of once a screen is there (screens.c). It ends as soon as
 * every screen is all right; udev starts it when one comes or goes. See
 * platform/system/README.md. */

#include "screens.h"

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef struct
{
  const char *folder;
  const char *cmdline;
  /* There once the ports have been let go of. */
  const char *let_go;
  /* There while setting up a screen that nobody uses was no use. */
  const char *gave_up;
  /* With a port's name behind it: there once its screen was in use. */
  const char *used;
  /* The tests do not wait as long. */
  double pace;
} Files;

static size_t
list (void *data, ScreensPort ports[SCREENS_PORTS])
{
  return screens_list (((const Files *) data)->folder, ports);
}

static bool
forced (void *data, const char *port)
{
  const Files *files = data;
  return access (files->let_go, F_OK) != 0 && screens_forced (files->cmdline, port);
}

static void
make (const char *path)
{
  int fd = open (path, O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
  /* It does it again next time, then. */
  if (fd < 0 || close (fd) != 0)
    fprintf (stderr, "cannot make %s: %s\n", path, strerror (errno));
}

static void
let_go (void *data)
{
  make (((const Files *) data)->let_go);
}

static bool
gave_up (void *data)
{
  return access (((const Files *) data)->gave_up, F_OK) == 0;
}

static void
keep (const char *path, bool on)
{
  if (on)
    make (path);
  else if (unlink (path) != 0 && errno != ENOENT)
    fprintf (stderr, "cannot remove %s: %s\n", path, strerror (errno));
}

static void
give_up (void *data, bool on)
{
  keep (((const Files *) data)->gave_up, on);
}

static bool
used_path (char *path, size_t length, void *data, const char *port)
{
  int written = snprintf (path, length, "%s%s", ((const Files *) data)->used, port);
  return written > 0 && (size_t) written < length;
}

static bool
was_used (void *data, const char *port)
{
  char path[512];
  return used_path (path, sizeof path, data, port) && access (path, F_OK) == 0;
}

static void
note_used (void *data, const char *port, bool on)
{
  char path[512];
  if (used_path (path, sizeof path, data, port))
    keep (path, on);
}

static bool
tell (void *data, const char *port, const char *word)
{
  if (screens_tell (((const Files *) data)->folder, port, word))
    return true;
  fprintf (stderr, "%s: cannot write \"%s\" to its status: %s\n", port, word, strerror (errno));
  return false;
}

static void
wait_for (void *data, double seconds)
{
  seconds *= ((const Files *) data)->pace;
  struct timespec left = { .tv_sec = (time_t) seconds,
                           .tv_nsec = (long) ((seconds - (double) (time_t) seconds) * 1e9) };
  while (nanosleep (&left, &left) != 0 && errno == EINTR)
    continue;
}

/* While a screen is gone, being stopped waits until it is back. */
static void
hold (void *data, bool on)
{
  (void) data;
  sigset_t ends;
  sigemptyset (&ends);
  sigaddset (&ends, SIGTERM);
  sigaddset (&ends, SIGINT);
  sigaddset (&ends, SIGHUP);
  sigprocmask (on ? SIG_BLOCK : SIG_UNBLOCK, &ends, NULL);
}

static const char *
from_environment (const char *name, const char *otherwise)
{
  const char *value = getenv (name);
  return value != NULL && value[0] != '\0' ? value : otherwise;
}

static bool
read_pace (const char *text, double *pace)
{
  char *end;
  *pace = strtod (text, &end);
  return end != text && *end == '\0' && isfinite (*pace) && *pace > 0 && *pace <= 1;
}

int
main (int argc, char **argv)
{
  Files files = { .folder = from_environment ("MFRUITOS_SCREENS_DRM", "/sys/class/drm"),
                  .cmdline = from_environment ("MFRUITOS_SCREENS_CMDLINE", "/proc/cmdline"),
                  .let_go = from_environment ("MFRUITOS_SCREENS_LET_GO", "/run/mfruitos-screens/let-go"),
                  .gave_up = from_environment ("MFRUITOS_SCREENS_GAVE_UP", "/run/mfruitos-screens/gave-up"),
                  .used = from_environment ("MFRUITOS_SCREENS_USED", "/run/mfruitos-screens/used-"),
                  .pace = 1 };
  for (int i = 1; i < argc; i++)
    {
      if (strcmp (argv[i], "--version") == 0)
        {
          printf ("mfruitos-screens %s\n", SYSTEM_VERSION);
          return 0;
        }
      if (strncmp (argv[i], "--pace=", 7) != 0 || !read_pace (argv[i] + 7, &files.pace))
        {
          fprintf (stderr, "usage: mfruitos-screens [--pace=PART] [--version]\n");
          return 2;
        }
    }
  const ScreensKernel kernel = { list, forced, let_go, tell, wait_for, hold,
                                 gave_up, give_up, was_used, note_used, &files };
  return screens_run (&kernel) ? 0 : 1;
}
