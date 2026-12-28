/* A screen on HDMI that is connected and does not say what it is.
 *
 * The kernel asks a screen for its details (EDID) once, when the hot-plug
 * line comes up. A monitor may take a second or two longer, and then nobody
 * asks: it has no sound, no name and no resolutions of its own, and the
 * compositor, which looks when the kernel says that a screen came or went,
 * does not set it up again. This asks again, and once the screen has
 * answered, has the kernel say that it went and came back. */

#include "screens.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* The waits before it asks again, in seconds: a monitor that is slow is there
 * in a few, one that is not in three minutes is not coming. */
static const double waits[] = { 2, 2, 4, 8, 16, 30, 30, 30, 30, 30 };
#define N_WAITS (sizeof waits / sizeof waits[0])
/* And from then on for a port that is forced on: the kernel says nothing when
 * its screen comes back. */
#define FORCED_WAIT 60.0
/* How long a screen is gone: until the compositor has heard of it. */
#define GONE 1.0
/* How often a screen is set up again before it is left. */
#define ENOUGH 3

typedef struct
{
  ScreensPort port;
  int times;
} SetUp;

/* How often this port's screen was set up again, to count on. */
static int *
times_of (SetUp done[SCREENS_PORTS], const char *port)
{
  for (size_t i = 0; i < SCREENS_PORTS; i++)
    {
      if (done[i].port.name[0] == '\0')
        snprintf (done[i].port.name, sizeof done[i].port.name, "%s", port);
      if (strcmp (done[i].port.name, port) == 0)
        return &done[i].times;
    }
  return NULL;
}

static bool
is_silent (const ScreensKernel *kernel, const char *port)
{
  ScreensPort ports[SCREENS_PORTS];
  size_t n = kernel->silent (kernel->data, ports);
  for (size_t i = 0; i < n; i++)
    if (strcmp (ports[i].name, port) == 0)
      return true;
  return false;
}

/* The silent ports that are not given up. */
static size_t
waiting (const ScreensKernel *kernel, SetUp done[SCREENS_PORTS], ScreensPort ports[SCREENS_PORTS])
{
  ScreensPort found[SCREENS_PORTS];
  size_t n_found = kernel->silent (kernel->data, found);
  size_t n = 0;
  for (size_t i = 0; i < n_found; i++)
    {
      const int *times = times_of (done, found[i].name);
      if (times != NULL && *times < ENOUGH)
        ports[n++] = found[i];
    }
  return n;
}

/* Has the kernel ask the screen again. A port that is forced on stays so: a
 * word asks only when it changes something, so it takes two. */
static bool
ask (const ScreensKernel *kernel, const char *port, bool forced)
{
  if (!forced)
    return kernel->tell (kernel->data, port, "detect");
  return kernel->tell (kernel->data, port, "on-digital") && kernel->tell (kernel->data, port, "on");
}

/* What pulling the cable out and in does. */
static bool
set_up_again (const ScreensKernel *kernel, const char *port, bool forced)
{
  kernel->hold (kernel->data, true);
  bool ok = kernel->tell (kernel->data, port, "off");
  if (ok)
    {
      kernel->wait (kernel->data, GONE);
      ok = kernel->tell (kernel->data, port, forced ? "on" : "detect");
    }
  kernel->hold (kernel->data, false);
  return ok;
}

bool
screens_run (const ScreensKernel *kernel)
{
  SetUp done[SCREENS_PORTS] = { 0 };
  ScreensPort ports[SCREENS_PORTS];
  size_t n = waiting (kernel, done, ports);
  for (size_t i = 0; i < n; i++)
    fprintf (stderr, "%s: a screen is connected and does not say what it is: asking again\n", ports[i].name);

  for (size_t round = 0; n > 0; round++)
    {
      bool patient = false;
      for (size_t i = 0; i < n; i++)
        patient = patient || kernel->forced (kernel->data, ports[i].name);
      if (round >= N_WAITS && !patient)
        {
          for (size_t i = 0; i < n; i++)
            fprintf (stderr, "%s: no answer: left as it is\n", ports[i].name);
          return true;
        }
      kernel->wait (kernel->data, round < N_WAITS ? waits[round] : FORCED_WAIT);

      /* Those still silent: another may have asked. */
      n = waiting (kernel, done, ports);
      for (size_t i = 0; i < n; i++)
        {
          const char *port = ports[i].name;
          bool forced = kernel->forced (kernel->data, port);
          if (!ask (kernel, port, forced))
            return false;
          if (is_silent (kernel, port))
            continue;
          fprintf (stderr, "%s: the screen answered: setting it up again\n", port);
          ++*times_of (done, port);
          if (!set_up_again (kernel, port, forced))
            return false;
        }
      n = waiting (kernel, done, ports);
    }
  return true;
}

/* The path of a port's file. */
static bool
path_of (char *path, size_t length, const char *folder, const char *port, const char *file)
{
  int written = snprintf (path, length, "%s/%s/%s", folder, port, file);
  return written > 0 && (size_t) written < length;
}

/* How many bytes a file begins with, up to length; -1 if it cannot be read. */
static ssize_t
begin (const char *path, char *bytes, size_t length)
{
  int fd = open (path, O_RDONLY | O_CLOEXEC);
  if (fd < 0)
    return -1;
  ssize_t n = read (fd, bytes, length);
  close (fd);
  return n;
}

size_t
screens_silent (const char *folder, ScreensPort ports[SCREENS_PORTS])
{
  size_t n = 0;
  DIR *dir = opendir (folder);
  if (dir == NULL)
    return 0;
  const struct dirent *entry;
  while (n < SCREENS_PORTS && (entry = readdir (dir)) != NULL)
    {
      char path[512];
      char status[16] = "";
      char edid;
      if (strncmp (entry->d_name, "card", 4) != 0 || strstr (entry->d_name, "-HDMI-A-") == NULL
          || strlen (entry->d_name) >= SCREENS_NAME)
        continue;
      if (!path_of (path, sizeof path, folder, entry->d_name, "status")
          || begin (path, status, sizeof status - 1) <= 0 || strcmp (status, "connected\n") != 0)
        continue;
      if (!path_of (path, sizeof path, folder, entry->d_name, "edid") || begin (path, &edid, 1) != 0)
        continue;
      strcpy (ports[n++].name, entry->d_name);
    }
  closedir (dir);
  return n;
}

bool
screens_forced (const char *cmdline, const char *port)
{
  /* "card1-HDMI-A-1" is "HDMI-A-1" there. */
  const char *name = strchr (port, '-');
  char line[4096];
  ssize_t length = begin (cmdline, line, sizeof line - 1);
  if (name == NULL || length <= 0)
    return false;
  line[length] = '\0';
  char wanted[SCREENS_NAME + 8];
  snprintf (wanted, sizeof wanted, "video=%s:", name + 1);

  /* The last one counts, as it does for the kernel. */
  bool forced = false;
  char *rest = NULL;
  for (char *word = strtok_r (line, " \t\n", &rest); word != NULL; word = strtok_r (NULL, " \t\n", &rest))
    if (strncmp (word, wanted, strlen (wanted)) == 0)
      {
        /* The mode ends at the first comma; the force is its last letter. */
        const char *mode = word + strlen (wanted);
        size_t end = strcspn (mode, ",");
        forced = end > 0 && (mode[end - 1] == 'D' || mode[end - 1] == 'e');
      }
  return forced;
}

bool
screens_tell (const char *folder, const char *port, const char *word)
{
  char path[512];
  if (!path_of (path, sizeof path, folder, port, "status"))
    return false;
  int fd = open (path, O_WRONLY | O_TRUNC | O_CLOEXEC);
  if (fd < 0)
    return false;
  ssize_t length = (ssize_t) strlen (word);
  bool ok = write (fd, word, (size_t) length) == length;
  return close (fd) == 0 && ok;
}
