/* A screen on HDMI that is connected and does not say what it is, asked again
 * and then set up again. See platform/system/README.md. */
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
} ScreensPort;

/* What this asks of the kernel and the clock; the tests have their own. */
typedef struct
{
  /* The ports whose screen is connected and has given no details. */
  size_t (*silent) (void *data, ScreensPort ports[SCREENS_PORTS]);
  /* cmdline.txt says that the port is on, whatever is plugged in. */
  bool (*forced) (void *data, const char *port);
  /* Writes a word to the port's status. */
  bool (*tell) (void *data, const char *port, const char *word);
  void (*wait) (void *data, double seconds);
  /* Between these two, nothing ends the program. */
  void (*hold) (void *data, bool on);
  void *data;
} ScreensKernel;

/* Asks until every connected screen has given its details, or it is no use.
 * False if the kernel does not let it. */
bool screens_run (const ScreensKernel *kernel);

/* The kernel's side, from its files: a folder like /sys/class/drm, and a file
 * like /proc/cmdline. */
size_t screens_silent (const char *folder, ScreensPort ports[SCREENS_PORTS]);
bool screens_forced (const char *cmdline, const char *port);
bool screens_tell (const char *folder, const char *port, const char *word);
