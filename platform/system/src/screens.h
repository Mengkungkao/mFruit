/* A screen on HDMI that is connected and does not say what it is, asked again
 * and then set up again; and a port that is forced on, let go of once a screen
 * is there. See platform/system/README.md. */
#pragma once

#include <stdbool.h>
#include <stddef.h>

/* The HDMI ports a computer may have, and the length of a port's name. */
#define SCREENS_PORTS 8
#define SCREENS_NAME 64

typedef struct
{
  /* The folder in /sys/class/drm: "card1-HDMI-A-1". */
  char name[SCREENS_NAME];
  /* The kernel counts a screen on it, and that has given its details. */
  bool connected;
  bool answered;
  /* Something draws on it: the desktop, the login screen or the console. */
  bool used;
} ScreensPort;

/* What this asks of the kernel and the clock; the tests have their own. */
typedef struct
{
  /* Every HDMI port. */
  size_t (*list) (void *data, ScreensPort ports[SCREENS_PORTS]);
  /* cmdline.txt says that the port is on, whatever is plugged in, and it has
   * not been let go of since the computer started. */
  bool (*forced) (void *data, const char *port);
  /* From now on none is forced on. */
  void (*let_go) (void *data);
  /* Writes a word to the port's status. */
  bool (*tell) (void *data, const char *port, const char *word);
  void (*wait) (void *data, double seconds);
  /* Between these two, nothing ends the program. */
  void (*hold) (void *data, bool on);
  /* That setting up a screen that nobody uses was no use, for the next time
   * that udev starts this. */
  bool (*gave_up) (void *data);
  void (*give_up) (void *data, bool on);
  /* That a port's screen was in use since it was plugged in. */
  bool (*was_used) (void *data, const char *port);
  void (*note_used) (void *data, const char *port, bool on);
  void *data;
} ScreensKernel;

/* Lets go of the ports that are forced on once any screen has given its
 * details, and asks until every connected one has, or it is no use. False if
 * the kernel does not let it. */
bool screens_run (const ScreensKernel *kernel);

/* The kernel's side, from its files: a folder like /sys/class/drm, and a file
 * like /proc/cmdline. */
size_t screens_list (const char *folder, ScreensPort ports[SCREENS_PORTS]);
bool screens_forced (const char *cmdline, const char *port);
bool screens_tell (const char *folder, const char *port, const char *word);
