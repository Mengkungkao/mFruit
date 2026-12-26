/* How the computer starts: who is logged in automatically, through the
 * raspi-config stand-in and the file it writes, and what the default target
 * says without the system bus. Asking systemd is tested on a bus by
 * tests/test_system.py. */

#include "boot.h"
#include "helpers.h"

#define DROPIN "root/etc/systemd/system/getty@tty1.service.d/autologin.conf"

static char *
autologin (Fixture *fixture)
{
  return system_boot_read_autologin (fixture->config);
}

static void
assert_autologin (Fixture *fixture, const char *text, const char *expected)
{
  g_autofree char *path = fixture_path (fixture, DROPIN);
  write_file (path, text);
  g_autofree char *who = autologin (fixture);
  g_assert_cmpstr (who, ==, expected);
}

static void
test_reading_autologin (Fixture *fixture, gconstpointer data)
{
  g_autofree char *nobody = autologin (fixture);
  g_assert_cmpstr (nobody, ==, "");

  /* As raspi-config writes it. */
  assert_autologin (fixture, "[Service]\nExecStart=\nExecStart=-/sbin/agetty --autologin ann --noclear %I $TERM\n",
                    "ann");
  assert_autologin (fixture, "[Service]\nExecStart=\nExecStart=-/sbin/agetty --noclear --autologin bob.b-2\n",
                    "bob.b-2");
  /* No one, or a line that is not in force. */
  assert_autologin (fixture, "", "");
  assert_autologin (fixture, "[Service]\nExecStart=\nExecStart=-/sbin/agetty --noclear %I $TERM\n", "");
  assert_autologin (fixture, "[Service]\n#ExecStart=-/sbin/agetty --autologin ann --noclear %I $TERM\n", "");
  assert_autologin (fixture, "[Service]\nExecStart=-/sbin/agetty --autologin ann %I\nExecStart=\n"
                             "ExecStart=-/sbin/agetty --noclear %I\n", "");
}

static void
test_changing_autologin (Fixture *fixture, gconstpointer data)
{
  g_autoptr (GError) error = NULL;
  /* raspi-config logs in whoever it runs for. */
  g_assert_true (system_boot_set_autologin (fixture->config, "ann", &error));
  g_assert_no_error (error);
  g_autofree char *calls = fixture_calls (fixture);
  g_assert_cmpstr (calls, ==, "ann nonint do_autologin 1\n");
  g_autofree char *ann = autologin (fixture);
  g_assert_cmpstr (ann, ==, "ann");

  g_assert_true (system_boot_set_autologin (fixture->config, "bob.b-2", &error));
  g_autofree char *bob = autologin (fixture);
  g_assert_cmpstr (bob, ==, "bob.b-2");

  /* raspi-config does nothing when it does not know for whom. */
  fixture_forget_calls (fixture);
  g_assert_true (system_boot_set_autologin (fixture->config, "", &error));
  g_autofree char *off = fixture_calls (fixture);
  g_assert_cmpstr (off, ==, "bob.b-2 nonint do_autologin 0\n");
  g_autofree char *nobody = autologin (fixture);
  g_assert_cmpstr (nobody, ==, "");

  fixture_state (fixture, "fail-do_autologin", "read-only file system");
  g_assert_false (system_boot_set_autologin (fixture->config, "ann", &error));
  g_assert_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED);
  g_assert_cmpstr (error->message, ==,
                   "raspi-config nonint do_autologin 1 failed with exit status 1: read-only file system");
}

static void
test_targets (void)
{
  g_assert_cmpstr (system_boot_of_target ("graphical.target"), ==, "desktop");
  g_assert_cmpstr (system_boot_of_target ("runlevel5.target"), ==, "desktop");
  g_assert_cmpstr (system_boot_of_target ("multi-user.target"), ==, "console");
  g_assert_cmpstr (system_boot_of_target ("runlevel3.target"), ==, "console");
  g_assert_null (system_boot_of_target ("rescue.target"));
}

static void
test_without_the_bus (Fixture *fixture, gconstpointer data)
{
  g_autoptr (GError) error = NULL;
  g_assert_null (system_boot_read_to (fixture->config, &error));
  g_assert_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED);
  g_assert_cmpstr (error->message, ==, "not on the system bus");
  g_clear_error (&error);
  g_assert_false (system_boot_set_to (fixture->config, "desktop", &error));
  g_assert_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  ADD ("/boot/reading-autologin", test_reading_autologin);
  ADD ("/boot/changing-autologin", test_changing_autologin);
  g_test_add_func ("/boot/targets", test_targets);
  ADD ("/boot/without-the-bus", test_without_the_bus);
  return g_test_run ();
}
