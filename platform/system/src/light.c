#include "light.h"

#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <linux/videodev2.h>
#include <stdio.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

/* How much green makes orange with all of the red. */
#define ORANGE_GREEN 0.25
#define SECTOR 512

LightColour
light_colour (gboolean warning, gboolean camera, gboolean microphone, gboolean copying)
{
  return warning ? LIGHT_RED : camera ? LIGHT_GREEN : microphone ? LIGHT_ORANGE : copying ? LIGHT_BLUE : LIGHT_OFF;
}

const char *
light_name (LightColour colour)
{
  static const char *const names[] = { "off", "blue", "orange", "green", "red" };
  return names[colour];
}

static guint64
read_number (const char *path, guint64 otherwise)
{
  g_autofree char *text = NULL;
  return g_file_get_contents (path, &text, NULL, NULL) ? g_ascii_strtoull (text, NULL, 10) : otherwise;
}

/* A file of the kernel's: written in one go, never replaced. */
static gboolean
write_number (const char *path, guint64 number)
{
  const int fd = open (path, O_WRONLY | O_CLOEXEC);
  if (fd < 0)
    return FALSE;
  char text[24];
  const int length = g_snprintf (text, sizeof text, "%" G_GUINT64_FORMAT "\n", number);
  const gboolean written = write (fd, text, (size_t) length) == length;
  return close (fd) == 0 && written;
}

static gboolean
set_led (const char *leds, const char *name, double share)
{
  g_autofree char *most = g_strdup_printf ("%s/whisplay:%s/max_brightness", leds, name);
  g_autofree char *now = g_strdup_printf ("%s/whisplay:%s/brightness", leds, name);
  const guint64 max = read_number (most, 1);
  /* An LED that can only be on or off is on for any part. */
  return write_number (now, share <= 0 ? 0 : MAX (1, (guint64) ((double) max * share + 0.5)));
}

gboolean
light_show (const char *leds, LightColour colour)
{
  const gboolean red = set_led (leds, "red", colour == LIGHT_RED || colour == LIGHT_ORANGE ? 1 : 0);
  const gboolean green = set_led (leds, "green",
                                  colour == LIGHT_GREEN ? 1 : colour == LIGHT_ORANGE ? ORANGE_GREEN : 0);
  const gboolean blue = set_led (leds, "blue", colour == LIGHT_BLUE ? 1 : 0);
  return red && green && blue;
}

gboolean
light_microphone (const char *asound)
{
  g_autofree char *pattern = g_strconcat (asound, "/card*/pcm*c/sub*/status", NULL);
  glob_t found = { 0 };
  gboolean running = FALSE;
  if (glob (pattern, GLOB_NOSORT, NULL, &found) == 0)
    for (size_t i = 0; i < found.gl_pathc && !running; i++)
      {
        /* "closed", or "state: RUNNING" and more. A sound server that only
         * holds it open has stopped it. */
        g_autofree char *text = NULL;
        running = g_file_get_contents (found.gl_pathv[i], &text, NULL, NULL) && g_str_has_prefix (text, "state: RUNNING");
      }
  globfree (&found);
  return running;
}

typedef struct {
  guint64 count;
  gboolean seen;
} Count;

LightCounts *
light_counts_new (void)
{
  return g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
}

/* How far `name` has moved on; 0 the first time. */
static guint64
moved (LightCounts *counts, const char *name, guint64 count)
{
  Count *before = g_hash_table_lookup (counts, name);
  if (before == NULL)
    {
      before = g_new0 (Count, 1);
      before->count = count;
      g_hash_table_insert (counts, g_strdup (name), before);
    }
  const guint64 by = count > before->count ? count - before->count : 0;
  before->count = count;
  before->seen = TRUE;
  return by;
}

static gboolean
not_seen (gpointer name, gpointer value, gpointer data)
{
  Count *count = value;
  const gboolean gone = !count->seen;
  count->seen = FALSE;
  return gone;
}

guint64
light_drives (const char *blocks, const char *system, LightCounts *counts)
{
  guint64 bytes = 0;
  g_autoptr (GDir) dir = g_dir_open (blocks, 0, NULL);
  const char *name;
  while (dir != NULL && (name = g_dir_read_name (dir)) != NULL)
    {
      if (g_strcmp0 (name, system) == 0)
        continue;
      /* It is a link to where the drive is connected. */
      g_autofree char *link = g_build_filename (blocks, name, NULL);
      g_autofree char *target = g_file_read_link (link, NULL);
      if (!g_str_has_prefix (name, "mmcblk") && (target == NULL || strstr (target, "/usb") == NULL))
        continue;
      g_autofree char *file = g_build_filename (link, "stat", NULL);
      g_autofree char *text = NULL;
      guint64 in, out;
      if (g_file_get_contents (file, &text, NULL, NULL)
          && sscanf (text, "%*u %*u %" G_GUINT64_FORMAT " %*u %*u %*u %" G_GUINT64_FORMAT, &in, &out) == 2)
        bytes += moved (counts, name, (in + out) * SECTOR);
    }
  g_hash_table_foreach_remove (counts, not_seen, NULL);
  return bytes;
}

char *
light_drive_of (const char *numbers, const char *path)
{
  struct stat about;
  if (stat (path, &about) != 0)
    return NULL;
  g_autofree char *link = g_strdup_printf ("%s/%u:%u", numbers, major (about.st_dev), minor (about.st_dev));
  g_autofree char *target = g_file_read_link (link, NULL);
  /* "../../devices/…/block/mmcblk0/mmcblk0p2" */
  const char *at = target != NULL ? strstr (target, "/block/") : NULL;
  return at == NULL ? NULL : g_strndup (at + 7, strcspn (at + 7, "/"));
}

static gboolean
is_number (const char *name)
{
  return *name != '\0' && strspn (name, "0123456789") == strlen (name);
}

guint64
light_transfers (const char *processes, LightCounts *counts)
{
  static const char *const copiers[] = { "sftp-server", "sftp", "scp", "rsync", NULL };
  guint64 bytes = 0;
  g_autoptr (GDir) dir = g_dir_open (processes, 0, NULL);
  const char *pid;
  while (dir != NULL && (pid = g_dir_read_name (dir)) != NULL)
    {
      if (!is_number (pid))
        continue;
      g_autofree char *comm = g_build_filename (processes, pid, "comm", NULL);
      g_autofree char *name = NULL;
      if (!g_file_get_contents (comm, &name, NULL, NULL) || !g_strv_contains (copiers, g_strchomp (name)))
        continue;
      g_autofree char *io = g_build_filename (processes, pid, "io", NULL);
      g_autofree char *text = NULL;
      guint64 in, out;
      if (g_file_get_contents (io, &text, NULL, NULL)
          && sscanf (text, "rchar: %" G_GUINT64_FORMAT " wchar: %" G_GUINT64_FORMAT, &in, &out) == 2)
        bytes += moved (counts, pid, in + out);
    }
  g_hash_table_foreach_remove (counts, not_seen, NULL);
  return bytes;
}

gboolean
light_is_open (const char *processes, const char *const *files)
{
  g_autofree char *self = g_strdup_printf ("%d", (int) getpid ());
  g_autoptr (GDir) dir = g_dir_open (processes, 0, NULL);
  const char *pid;
  while (dir != NULL && (pid = g_dir_read_name (dir)) != NULL)
    {
      if (!is_number (pid) || g_str_equal (pid, self))
        continue;
      g_autofree char *folder = g_build_filename (processes, pid, "fd", NULL);
      g_autoptr (GDir) open_files = g_dir_open (folder, 0, NULL);
      const char *fd;
      while (open_files != NULL && (fd = g_dir_read_name (open_files)) != NULL)
        {
          g_autofree char *link = g_build_filename (folder, fd, NULL);
          g_autofree char *target = g_file_read_link (link, NULL);
          if (target != NULL && g_strv_contains (files, target))
            return TRUE;
        }
    }
  return FALSE;
}

gboolean
light_is_camera (const char *driver, guint32 capabilities)
{
  static const char *const inside[] = { "bcm2835-codec", "bcm2835-isp", "rpi-hevc-dec", "pispbe", NULL };
  const guint32 capture = V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_VIDEO_CAPTURE_MPLANE;
  const guint32 other = V4L2_CAP_VIDEO_M2M | V4L2_CAP_VIDEO_M2M_MPLANE | V4L2_CAP_VIDEO_OUTPUT
                        | V4L2_CAP_VIDEO_OUTPUT_MPLANE;
  return (capabilities & capture) != 0 && (capabilities & other) == 0 && !g_strv_contains (inside, driver);
}

struct _LightCameras {
  char *devices;
  char *processes;
  GHashTable *looked_at; /* every video device there is, by its path */
  GPtrArray *cameras;    /* the paths of those that are one, ended by NULL */
  int opened;            /* inotify: somebody opens one */
  gboolean maybe;        /* somebody may have one open */
};

LightCameras *
light_cameras_new (const char *devices, const char *processes)
{
  LightCameras *cameras = g_new0 (LightCameras, 1);
  cameras->devices = g_strdup (devices);
  cameras->processes = g_strdup (processes);
  cameras->looked_at = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  cameras->cameras = g_ptr_array_new_null_terminated (0, g_free, TRUE);
  cameras->opened = inotify_init1 (IN_NONBLOCK | IN_CLOEXEC);
  return cameras;
}

void
light_cameras_free (LightCameras *cameras)
{
  if (cameras == NULL)
    return;
  if (cameras->opened >= 0)
    close (cameras->opened);
  g_ptr_array_unref (cameras->cameras);
  g_hash_table_unref (cameras->looked_at);
  g_free (cameras->devices);
  g_free (cameras->processes);
  g_free (cameras);
}

static int
ask (int fd, unsigned long request, void *argument)
{
  int result;
  do
    result = ioctl (fd, request, argument);
  while (result < 0 && errno == EINTR);
  return result;
}

static guint32
capabilities_of (int fd, char driver[17])
{
  struct v4l2_capability about = { 0 };
  if (ask (fd, VIDIOC_QUERYCAP, &about) != 0)
    return 0;
  g_strlcpy (driver, (const char *) about.driver, 17);
  return (about.capabilities & V4L2_CAP_DEVICE_CAPS) != 0 ? about.device_caps : about.capabilities;
}

/* Cameras come and go: a USB one is pulled out. */
static void
look_for_cameras (LightCameras *cameras)
{
  g_autoptr (GHashTable) there = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  g_autoptr (GDir) dir = g_dir_open (cameras->devices, 0, NULL);
  const char *name;
  while (dir != NULL && (name = g_dir_read_name (dir)) != NULL)
    if (g_str_has_prefix (name, "video") && is_number (name + 5))
      g_hash_table_add (there, g_build_filename (cameras->devices, name, NULL));

  GHashTableIter all;
  gpointer path;
  g_hash_table_iter_init (&all, cameras->looked_at);
  while (g_hash_table_iter_next (&all, &path, NULL))
    if (!g_hash_table_contains (there, path))
      {
        guint at;
        if (g_ptr_array_find_with_equal_func (cameras->cameras, path, g_str_equal, &at))
          g_ptr_array_remove_index (cameras->cameras, at);
        g_hash_table_iter_remove (&all);
      }
  g_hash_table_iter_init (&all, there);
  while (g_hash_table_iter_next (&all, &path, NULL))
    {
      if (g_hash_table_contains (cameras->looked_at, path))
        continue;
      const int fd = open (path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
      if (fd < 0)
        continue; /* udev is still at it: the next time. */
      g_hash_table_add (cameras->looked_at, g_strdup (path));
      char driver[17] = "";
      const guint32 capabilities = capabilities_of (fd, driver);
      close (fd);
      if (!light_is_camera (driver, capabilities))
        continue;
      g_info ("a camera: %s (%s)", (const char *) path, driver);
      g_ptr_array_add (cameras->cameras, g_strdup (path));
      if (cameras->opened >= 0)
        inotify_add_watch (cameras->opened, path, IN_OPEN);
      cameras->maybe = TRUE;
    }
}

/* Somebody has the camera's buffers: then it does not let go of them for us.
 * Asking for none changes nothing for anybody. */
static gboolean
gives_pictures (const char *path)
{
  const int fd = open (path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
  if (fd < 0)
    return errno == EBUSY;
  char driver[17] = "";
  const guint32 capabilities = capabilities_of (fd, driver);
  struct v4l2_requestbuffers none = { 0 };
  none.type = (capabilities & V4L2_CAP_VIDEO_CAPTURE) != 0 ? V4L2_BUF_TYPE_VIDEO_CAPTURE
                                                         : V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
  none.memory = V4L2_MEMORY_MMAP;
  const gboolean busy = ask (fd, VIDIOC_REQBUFS, &none) != 0 && errno == EBUSY;
  close (fd);
  return busy;
}

gboolean
light_cameras_in_use (LightCameras *cameras)
{
  look_for_cameras (cameras);
  if (cameras->cameras->len == 0)
    return FALSE;
  char events[4096];
  while (cameras->opened >= 0 && read (cameras->opened, events, sizeof events) > 0)
    cameras->maybe = TRUE;
  /* Looking through every process is only for when somebody opened one. */
  if (!cameras->maybe)
    return FALSE;
  const char *const *paths = (const char *const *) cameras->cameras->pdata;
  cameras->maybe = light_is_open (cameras->processes, paths);
  if (!cameras->maybe)
    return FALSE;
  for (guint i = 0; i < cameras->cameras->len; i++)
    if (gives_pictures (paths[i]))
      return TRUE;
  return FALSE;
}
