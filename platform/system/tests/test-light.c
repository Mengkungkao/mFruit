/* Which colour the light shows, and what it sees of the microphones, the
 * cameras and the copying, in folders like the kernel's. */
#define _GNU_SOURCE
#include "helpers.h"
#include "light.h"

#include <fcntl.h>
#include <linux/videodev2.h>
#include <sys/sysmacros.h>

typedef struct {
  char *dir;
} Place;

static void
set_up (Place *f, gconstpointer data)
{
  f->dir = g_dir_make_tmp ("light-XXXXXX", NULL);
}

static void
tear_down (Place *f, gconstpointer data)
{
  remove_tree (f->dir);
  g_free (f->dir);
}

static void
put (Place *f, const char *name, const char *text)
{
  g_autofree char *path = g_build_filename (f->dir, name, NULL);
  write_file (path, text);
}

static void
link_to (Place *f, const char *name, const char *target)
{
  g_autofree char *path = g_build_filename (f->dir, name, NULL);
  g_autofree char *folder = g_path_get_dirname (path);
  g_mkdir_with_parents (folder, 0755);
  g_assert_cmpint (symlink (target, path), ==, 0);
}

static void
test_colour (Place *f, gconstpointer data)
{
  g_assert_cmpint (light_colour (FALSE, FALSE, FALSE, FALSE), ==, LIGHT_OFF);
  g_assert_cmpint (light_colour (FALSE, FALSE, FALSE, TRUE), ==, LIGHT_BLUE);
  g_assert_cmpint (light_colour (FALSE, FALSE, TRUE, TRUE), ==, LIGHT_ORANGE);
  g_assert_cmpint (light_colour (FALSE, TRUE, TRUE, TRUE), ==, LIGHT_GREEN);
  g_assert_cmpint (light_colour (TRUE, TRUE, TRUE, TRUE), ==, LIGHT_RED);
}

static void
expect (Place *f, LightColour colour, const char *red, const char *green, const char *blue)
{
  g_assert_true (light_show (f->dir, colour));
  const char *const wanted[][2] = { { "red", red }, { "green", green }, { "blue", blue } };
  for (int i = 0; i < 3; i++)
    {
      g_autofree char *path = g_strdup_printf ("%s/whisplay:%s/brightness", f->dir, wanted[i][0]);
      g_autofree char *text = read_file (path);
      /* The kernel's file is not a file: what was there before stays behind it. */
      *strchrnul (text, '\n') = '\0';
      g_assert_cmpstr (text, ==, wanted[i][1]);
    }
}

static void
test_show (Place *f, gconstpointer data)
{
  g_assert_false (light_show (f->dir, LIGHT_RED));
  put (f, "whisplay:red/max_brightness", "1\n");
  put (f, "whisplay:green/max_brightness", "255\n");
  put (f, "whisplay:blue/max_brightness", "1\n");
  put (f, "whisplay:red/brightness", "0\n");
  put (f, "whisplay:green/brightness", "0\n");
  put (f, "whisplay:blue/brightness", "0\n");
  expect (f, LIGHT_RED, "1", "0", "0");
  expect (f, LIGHT_ORANGE, "1", "64", "0");
  expect (f, LIGHT_GREEN, "0", "255", "0");
  expect (f, LIGHT_BLUE, "0", "0", "1");
  expect (f, LIGHT_OFF, "0", "0", "0");
}

static void
test_microphone (Place *f, gconstpointer data)
{
  g_assert_false (light_microphone (f->dir));
  put (f, "card1/pcm0c/sub0/status", "closed\n");
  /* It plays something. */
  put (f, "card1/pcm0p/sub0/status", "state: RUNNING\nowner_pid   : 1\n");
  g_assert_false (light_microphone (f->dir));
  put (f, "card1/pcm0c/sub0/status", "state: PREPARED\nowner_pid   : 1\n");
  g_assert_false (light_microphone (f->dir));
  put (f, "card1/pcm0c/sub0/status", "state: RUNNING\nowner_pid   : 1\n");
  g_assert_true (light_microphone (f->dir));
}

#define STAT(in, out) "  10 0 " #in " 5 20 0 " #out " 7 0 9 9\n"

static void
test_drives (Place *f, gconstpointer data)
{
  put (f, "pci/usb2/2-1/block/sda/stat", STAT (100, 0));
  put (f, "pci/sata/block/sdb/stat", STAT (100, 0));
  put (f, "mmc/block/mmcblk0/stat", STAT (100, 0));
  put (f, "mmc/block/mmcblk1/stat", STAT (100, 0));
  link_to (f, "block/sda", "../pci/usb2/2-1/block/sda");
  link_to (f, "block/sdb", "../pci/sata/block/sdb");
  link_to (f, "block/mmcblk0", "../mmc/block/mmcblk0");
  link_to (f, "block/mmcblk1", "../mmc/block/mmcblk1");
  g_autofree char *blocks = g_build_filename (f->dir, "block", NULL);
  g_autoptr (GHashTable) counts = light_counts_new ();
  /* What they did before counts for nothing. */
  g_assert_cmpuint (light_drives (blocks, "mmcblk0", counts), ==, 0);
  g_assert_cmpuint (light_drives (blocks, "mmcblk0", counts), ==, 0);
  put (f, "pci/usb2/2-1/block/sda/stat", STAT (110, 10));
  put (f, "pci/sata/block/sdb/stat", STAT (900, 900));
  put (f, "mmc/block/mmcblk0/stat", STAT (900, 900));
  put (f, "mmc/block/mmcblk1/stat", STAT (100, 2));
  g_assert_cmpuint (light_drives (blocks, "mmcblk0", counts), ==, (20 + 2) * 512);
  g_assert_cmpuint (light_drives (blocks, "mmcblk0", counts), ==, 0);
  /* Pulled out, and another put in under its name. */
  g_autofree char *link = g_build_filename (blocks, "sda", NULL);
  g_unlink (link);
  g_assert_cmpuint (light_drives (blocks, "mmcblk0", counts), ==, 0);
  put (f, "pci/usb2/2-1/block/sda/stat", STAT (5000, 0));
  link_to (f, "block/sda", "../pci/usb2/2-1/block/sda");
  g_assert_cmpuint (light_drives (blocks, "mmcblk0", counts), ==, 0);
}

static void
test_transfers (Place *f, gconstpointer data)
{
  g_autoptr (GHashTable) counts = light_counts_new ();
  put (f, "10/comm", "sftp-server\n");
  put (f, "10/io", "rchar: 1000\nwchar: 1000\nsyscr: 1\n");
  put (f, "11/comm", "bash\n");
  put (f, "11/io", "rchar: 1000\nwchar: 1000\nsyscr: 1\n");
  put (f, "self/comm", "rsync\n");
  g_assert_cmpuint (light_transfers (f->dir, counts), ==, 0);
  put (f, "10/io", "rchar: 1500\nwchar: 1700\nsyscr: 1\n");
  put (f, "11/io", "rchar: 9000\nwchar: 9000\nsyscr: 1\n");
  g_assert_cmpuint (light_transfers (f->dir, counts), ==, 1200);
  g_assert_cmpuint (light_transfers (f->dir, counts), ==, 0);
}

static void
test_cameras (Place *f, gconstpointer data)
{
  /* As the kernel of a Raspberry Pi 4 says them. */
  g_assert_true (light_is_camera ("uvcvideo", V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_STREAMING));
  g_assert_false (light_is_camera ("uvcvideo", V4L2_CAP_META_CAPTURE | V4L2_CAP_STREAMING));
  g_assert_true (light_is_camera ("unicam", V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_STREAMING | V4L2_CAP_IO_MC));
  g_assert_false (light_is_camera ("bcm2835-codec", V4L2_CAP_VIDEO_M2M_MPLANE | V4L2_CAP_STREAMING));
  g_assert_false (light_is_camera ("bcm2835-isp", V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_STREAMING));
  g_assert_false (light_is_camera ("rpi-hevc-dec", V4L2_CAP_VIDEO_M2M_MPLANE | V4L2_CAP_STREAMING));

  /* A file is no camera. */
  put (f, "dev/video0", "");
  g_autofree char *devices = g_build_filename (f->dir, "dev", NULL);
  LightCameras *cameras = light_cameras_new (devices, f->dir);
  g_assert_false (light_cameras_in_use (cameras));
  g_assert_false (light_cameras_in_use (cameras));
  light_cameras_free (cameras);

  const char *const files[] = { "/dev/video0", NULL };
  link_to (f, "12/fd/3", "/dev/null");
  g_assert_false (light_is_open (f->dir, files));
  link_to (f, "12/fd/4", "/dev/video0");
  g_assert_true (light_is_open (f->dir, files));
}

static void
test_drive_of (Place *f, gconstpointer data)
{
  struct stat about;
  g_assert_cmpint (g_stat (f->dir, &about), ==, 0);
  g_assert_null (light_drive_of (f->dir, f->dir));
  g_autofree char *name = g_strdup_printf ("%u:%u", major (about.st_dev), minor (about.st_dev));
  link_to (f, name, "../../devices/platform/mmc/block/mmcblk0/mmcblk0p2");
  g_autofree char *drive = light_drive_of (f->dir, f->dir);
  g_assert_cmpstr (drive, ==, "mmcblk0");
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
#define TEST(name) g_test_add ("/light/" #name, Place, NULL, set_up, test_##name, tear_down)
  TEST (colour);
  TEST (show);
  TEST (microphone);
  TEST (drives);
  TEST (transfers);
  TEST (cameras);
  TEST (drive_of);
  return g_test_run ();
}
