/* How a built-in panel is turned at the start: one option on the line of
 * cmdline.txt, and nothing else there may change. */

#include "panel.h"
#include "helpers.h"

#define CMDLINE "root/boot/firmware/cmdline.txt"
#define START "console=tty1 root=PARTUUID=1-02  rootwait quiet splash video=HDMI-A-1:1920x1080@60D"

static void
assert_line (const char *line, const char *rotation, const char *expected)
{
  g_autofree char *changed = system_panel_line (line, "DSI-1", rotation);
  g_assert_cmpstr (changed, ==, expected);
}

static void
test_line (Fixture *fixture, gconstpointer data)
{
  assert_line (START, "0", START);
  assert_line (START, "90", START " video=DSI-1:panel_orientation=left_side_up");
  assert_line (START, "180", START " video=DSI-1:panel_orientation=upside_down");
  assert_line (START, "270", START " video=DSI-1:panel_orientation=right_side_up");
  /* In place of the one there is, also of another port. */
  assert_line (START " video=DSI-1:panel_orientation=left_side_up", "270",
               START " video=DSI-1:panel_orientation=right_side_up");
  assert_line ("a video=DSI-2:panel_orientation=upside_down b", "0", "a b");
  /* What someone wrote by hand stays. */
  assert_line ("a video=DSI-1:480x640@60,panel_orientation=upside_down b", "0",
               "a video=DSI-1:480x640@60,panel_orientation=upside_down b");
  assert_line ("a b ", "90", "a b video=DSI-1:panel_orientation=left_side_up");
}

static void
assert_rotation (Fixture *fixture, const char *expected)
{
  g_autoptr (GError) error = NULL;
  g_autofree char *rotation = system_panel_read_rotation (fixture->config, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (rotation, ==, expected);
}

static void
assert_file (Fixture *fixture, const char *name, const char *expected)
{
  g_autofree char *path = fixture_path (fixture, name);
  g_autofree char *text = read_file (path);
  g_assert_cmpstr (text, ==, expected);
}

static void
test_file (Fixture *fixture, gconstpointer data)
{
  g_autoptr (GError) error = NULL;
  /* Not a Raspberry Pi. */
  assert_rotation (fixture, "0");
  g_assert_false (system_panel_set_rotation (fixture->config, "90", &error));
  g_assert_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED);
  g_clear_error (&error);

  g_autofree char *path = fixture_path (fixture, CMDLINE);
  write_file (path, START "\r\nnot read\n");
  assert_rotation (fixture, "0");
  /* No such screen: the file stays as it is. */
  g_assert_false (system_panel_set_rotation (fixture->config, "90", &error));
  g_assert_cmpstr (error->message, ==, "no built-in screen is connected");
  g_clear_error (&error);
  assert_file (fixture, CMDLINE, START "\r\nnot read\n");

  g_autofree char *other = fixture_path (fixture, "root/sys/class/drm/card1-DSI-1/status");
  write_file (other, "disconnected\n");
  g_autofree char *status = fixture_path (fixture, "root/sys/class/drm/card1-DSI-2/status");
  write_file (status, "connected\n");
  g_assert_true (system_panel_set_rotation (fixture->config, "270", &error));
  assert_file (fixture, CMDLINE, START " video=DSI-2:panel_orientation=right_side_up\r\nnot read\n");
  assert_rotation (fixture, "270");
  g_assert_true (system_panel_set_rotation (fixture->config, "90", &error));
  assert_rotation (fixture, "90");
  /* The first line is kept, not the last. */
  assert_file (fixture, CMDLINE ".before-rotation", START "\r\nnot read\n");
  /* Back, also once the screen has been taken off. */
  write_file (status, "disconnected\n");
  g_assert_true (system_panel_set_rotation (fixture->config, "0", &error));
  assert_file (fixture, CMDLINE, START "\r\nnot read\n");

  /* A line that is empty would leave a computer that does not start. */
  write_file (status, "connected\n");
  write_file (path, "");
  g_assert_false (system_panel_set_rotation (fixture->config, "90", &error));
  assert_file (fixture, CMDLINE, "");
}

int
main (int argc, char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/panel/line", Fixture, NULL, fixture_set_up, test_line, fixture_tear_down);
  g_test_add ("/panel/file", Fixture, NULL, fixture_set_up, test_file, fixture_tear_down);
  return g_test_run ();
}
