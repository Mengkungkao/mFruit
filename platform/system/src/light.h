/* The light of a HAT with a red, a green and a blue LED (the Whisplay HAT
 * Plus): which colour it shows, and what it looks at for that: the
 * microphones, the cameras, and files that are being copied. */
#pragma once

#include <glib.h>

G_BEGIN_DECLS

typedef enum {
  LIGHT_OFF,
  LIGHT_BLUE,   /* files are being copied */
  LIGHT_ORANGE, /* a microphone is in use */
  LIGHT_GREEN,  /* a camera is in use */
  LIGHT_RED,    /* a warning; it blinks */
} LightColour;

/* The most important one. */
LightColour light_colour (gboolean warning, gboolean camera, gboolean microphone, gboolean copying);
const char *light_name (LightColour colour);

/* Shows it on the LEDs whisplay:red, :green and :blue of a folder like
 * /sys/class/leds. FALSE if one cannot be written. */
gboolean light_show (const char *leds, LightColour colour);

/* Whether a microphone is being recorded from, by a folder like
 * /proc/asound. */
gboolean light_microphone (const char *asound);

/* What was counted the last time, for what only moves on. */
typedef GHashTable LightCounts;
LightCounts *light_counts_new (void);

/* How many bytes were read from and written to USB drives and memory cards
 * since the last time, by a folder like /sys/block. A drive that is new
 * counts from now. Not the one the system runs from, whose name is
 * `system`. */
guint64 light_drives (const char *blocks, const char *system, LightCounts *counts);
/* The name of the drive that holds a file, such as "mmcblk0", by a folder
 * like /sys/dev/block. NULL if it is on none. To be freed. */
char *light_drive_of (const char *numbers, const char *path);

/* How many bytes the programs that copy files over SSH have moved since the
 * last time, by a folder like /proc. */
guint64 light_transfers (const char *processes, LightCounts *counts);

/* The cameras: which devices are one, and whether somebody has a picture
 * from it. */
typedef struct _LightCameras LightCameras;
LightCameras *light_cameras_new (const char *devices, const char *processes);
void light_cameras_free (LightCameras *cameras);
gboolean light_cameras_in_use (LightCameras *cameras);
/* Whether a program other than this one has one of the files open. */
gboolean light_is_open (const char *processes, const char *const *files);
/* Whether a video device with this driver and these capabilities gives
 * pictures from outside: not the computer's own codecs and scalers. */
gboolean light_is_camera (const char *driver, guint32 capabilities);

G_END_DECLS
