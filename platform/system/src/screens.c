/* A screen on HDMI that is connected and does not say what it is.
 *
 * The kernel asks a screen for its details (EDID) once, when the hot-plug
 * line comes up. A monitor may take a second or two longer, and then nobody
 * asks: it has no sound, no name and no resolutions of its own, and the
 * compositor, which looks when the kernel says that a screen came or went,
 * does not set it up again. This asks again, and once the screen has
 * answered, has the kernel say that it went and came back.
 *
 * A port that cmdline.txt forces on has a picture as the computer starts, for
 * a monitor that sleeps until it gets one. But it counts as a screen with
 * nothing plugged in, and the kernel says nothing when its screen goes. So it
 * is forced on until a screen has answered, and then follows its plug.
 *
 * The compositor may also look a moment before the kernel has the screen's
 * resolutions. It then has a screen without any, which it cannot turn on, and
 * does not look again. So when a screen is there and nothing draws on any,
 * that one is set up again too. But not one that was in use since it was
 * plugged in: the desktop turned that one off, because nobody is there. */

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
/* How long the desktop has to take a screen: the shell tries after two
 * seconds itself. */
#define UNUSED_WAIT 5.0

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
  size_t n = kernel->list (kernel->data, ports);
  for (size_t i = 0; i < n; i++)
    if (strcmp (ports[i].name, port) == 0)
      return ports[i].connected && !ports[i].answered;
  return false;
}

/* Once any screen has answered, the ports follow their plugs. */
static bool
let_go (const ScreensKernel *kernel)
{
  ScreensPort ports[SCREENS_PORTS];
  size_t n = kernel->list (kernel->data, ports);
  bool answered = false;
  bool any = false;
  for (size_t i = 0; i < n; i++)
    {
      answered = answered || ports[i].answered;
      any = any || kernel->forced (kernel->data, ports[i].name);
    }
  if (!answered || !any)
    return true;
  for (size_t i = 0; i < n; i++)
    {
      if (!kernel->forced (kernel->data, ports[i].name))
        continue;
      if (!kernel->tell (kernel->data, ports[i].name, "detect"))
        return false;
      fprintf (stderr, "%s: no longer forced on: on while something is plugged in\n", ports[i].name);
    }
  kernel->let_go (kernel->data);
  return true;
}

/* The silent ports that are not given up. */
static size_t
waiting (const ScreensKernel *kernel, SetUp done[SCREENS_PORTS], ScreensPort ports[SCREENS_PORTS])
{
  ScreensPort found[SCREENS_PORTS];
  size_t n_found = kernel->list (kernel->data, found);
  size_t n = 0;
  for (size_t i = 0; i < n_found; i++)
    {
      if (!found[i].connected || found[i].answered)
        continue;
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
set_up_again (const ScreensKernel *kernel, const char *port)
{
  kernel->hold (kernel->data, true);
  kernel->note_used (kernel->data, port, false);
  bool ok = kernel->tell (kernel->data, port, "off");
  if (ok)
    {
      kernel->wait (kernel->data, GONE);
      ok = kernel->tell (kernel->data, port, "detect");
    }
  kernel->hold (kernel->data, false);
  return ok;
}

/* The screens that are there while nothing draws on any, and nothing did. */
static size_t
unused (const ScreensKernel *kernel, ScreensPort ports[SCREENS_PORTS])
{
  ScreensPort found[SCREENS_PORTS];
  size_t n_found = kernel->list (kernel->data, found);
  size_t n = 0;
  for (size_t i = 0; i < n_found; i++)
    {
      if (found[i].used)
        return 0;
      if (found[i].connected && found[i].answered && !kernel->was_used (kernel->data, found[i].name))
        ports[n++] = found[i];
    }
  return n;
}

static bool
set_up_the_unused (const ScreensKernel *kernel)
{
  ScreensPort ports[SCREENS_PORTS];
  for (int times = 0; unused (kernel, ports) > 0; times++)
    {
      if (kernel->gave_up (kernel->data))
        return true;
      if (times == ENOUGH)
        {
          fprintf (stderr, "%s: still not in use: left as it is\n", ports[0].name);
          kernel->give_up (kernel->data, true);
          return true;
        }
      kernel->wait (kernel->data, UNUSED_WAIT);
      size_t n = unused (kernel, ports);
      for (size_t i = 0; i < n; i++)
        {
          fprintf (stderr, "%s: a screen is there and none is in use: setting it up again\n", ports[i].name);
          if (!set_up_again (kernel, ports[i].name))
            return false;
        }
    }
  /* In use, or gone: the next one is tried again. */
  if (kernel->gave_up (kernel->data))
    kernel->give_up (kernel->data, false);
  return true;
}

/* Which screens are in use, for the next time that udev starts this: one that
 * is turned off keeps it, and one that is unplugged does not. */
static void
note (const ScreensKernel *kernel)
{
  ScreensPort ports[SCREENS_PORTS];
  size_t n = kernel->list (kernel->data, ports);
  for (size_t i = 0; i < n; i++)
    {
      bool noted = kernel->was_used (kernel->data, ports[i].name);
      bool used = ports[i].connected && (ports[i].used || noted);
      if (used != noted)
        kernel->note_used (kernel->data, ports[i].name, used);
    }
}

bool
screens_run (const ScreensKernel *kernel)
{
  SetUp done[SCREENS_PORTS] = { 0 };
  ScreensPort ports[SCREENS_PORTS];
  note (kernel);
  if (!let_go (kernel))
    return false;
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
          if (!ask (kernel, port, kernel->forced (kernel->data, port)))
            return false;
          if (is_silent (kernel, port))
            continue;
          fprintf (stderr, "%s: the screen answered: setting it up again\n", port);
          ++*times_of (done, port);
          if (!set_up_again (kernel, port))
            return false;
        }
      if (!let_go (kernel))
        return false;
      n = waiting (kernel, done, ports);
    }
  bool ok = set_up_the_unused (kernel);
  note (kernel);
  return ok;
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
screens_list (const char *folder, ScreensPort ports[SCREENS_PORTS])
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
      char enabled[16] = "";
      char edid;
      if (strncmp (entry->d_name, "card", 4) != 0 || strstr (entry->d_name, "-HDMI-A-") == NULL
          || strlen (entry->d_name) >= SCREENS_NAME)
        continue;
      if (!path_of (path, sizeof path, folder, entry->d_name, "status")
          || begin (path, status, sizeof status - 1) <= 0)
        continue;
      ScreensPort *port = &ports[n++];
      strcpy (port->name, entry->d_name);
      port->connected = strcmp (status, "connected\n") == 0;
      /* One that does not say so is not touched. */
      port->used = port->connected
                   && (!path_of (path, sizeof path, folder, entry->d_name, "enabled")
                       || begin (path, enabled, sizeof enabled - 1) <= 0 || strcmp (enabled, "disabled\n") != 0);
      /* One that cannot be read is not one that says nothing. */
      port->answered = port->connected
                       && (!path_of (path, sizeof path, folder, entry->d_name, "edid") || begin (path, &edid, 1) != 0);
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
