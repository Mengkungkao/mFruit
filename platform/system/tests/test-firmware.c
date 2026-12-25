/* What the Raspberry Pi's firmware says about power and heat, through a
 * stand-in for vcgencmd. */

#include "firmware.h"
#include "helpers.h"

static void
vcgencmd (Fixture *fixture, const char *script)
{
  g_autofree char *path = fixture_path (fixture, "vcgencmd");
  g_autofree char *text = g_strconcat ("#!/bin/sh\n", script, NULL);
  write_file (path, text);
  g_assert_cmpint (g_chmod (path, 0755), ==, 0);
  fixture_setenv (fixture, "MFRUITOS_SYSTEM_VCGENCMD", path);
}

static void
test_reading (Fixture *fixture, gconstpointer data)
{
  g_autoptr (GError) error = NULL;
  guint32 flags = 1;
  vcgencmd (fixture, "[ \"$*\" = get_throttled ] && echo throttled=0x0\n");
  g_assert_true (system_firmware_throttled (fixture->config, &flags, &error));
  g_assert_no_error (error);
  g_assert_cmphex (flags, ==, 0);

  vcgencmd (fixture, "echo throttled=0x50005\n");
  g_assert_true (system_firmware_throttled (fixture->config, &flags, &error));
  g_assert_cmphex (flags, ==, 0x50005);

  vcgencmd (fixture, "echo throttled=0xE0000\n");
  g_assert_true (system_firmware_throttled (fixture->config, &flags, &error));
  g_assert_cmphex (flags, ==, 0xe0000);
}

static void
assert_fails (Fixture *fixture, const char *message)
{
  g_autoptr (GError) error = NULL;
  guint32 flags = 7;
  g_assert_false (system_firmware_throttled (fixture->config, &flags, &error));
  g_assert_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED);
  g_assert_cmpstr (error->message, ==, message);
  g_assert_cmpuint (flags, ==, 7);
}

static void
test_what_it_does_not_understand (Fixture *fixture, gconstpointer data)
{
  vcgencmd (fixture, "echo 'error=1 error_msg=\"Command not registered\"'\n");
  assert_fails (fixture, "vcgencmd get_throttled printed 'error=1 error_msg=\"Command not registered\"'");
  vcgencmd (fixture, "echo throttled=0x\n");
  assert_fails (fixture, "vcgencmd get_throttled printed 'throttled=0x'");
  vcgencmd (fixture, "echo throttled=0x5z\n");
  assert_fails (fixture, "vcgencmd get_throttled printed 'throttled=0x5z'");
  vcgencmd (fixture, "echo throttled=0x100000000\n");
  assert_fails (fixture, "vcgencmd get_throttled printed 'throttled=0x100000000'");
  vcgencmd (fixture, "true\n");
  assert_fails (fixture, "vcgencmd get_throttled printed ''");
}

static void
test_failing (Fixture *fixture, gconstpointer data)
{
  /* Another computer: there is no firmware to ask. */
  vcgencmd (fixture, "echo \"Can't open device file: /dev/vcio\" >&2; exit 255\n");
  assert_fails (fixture, "vcgencmd get_throttled failed with exit status 255: Can't open device file: /dev/vcio");
  g_autofree char *missing = fixture_path (fixture, "missing");
  fixture_setenv (fixture, "MFRUITOS_SYSTEM_VCGENCMD", missing);
  g_autofree char *message = g_strdup_printf ("%s is not installed", missing);
  assert_fails (fixture, message);
}

/* It answers at once or not at all: raspi-config's long time is not for it. */
static void
test_hanging (Fixture *fixture, gconstpointer data)
{
  fixture_setenv (fixture, "MFRUITOS_SYSTEM_TIMEOUT", "1");
  vcgencmd (fixture, "exec sleep 30\n");
  gint64 started = g_get_monotonic_time ();
  assert_fails (fixture, "vcgencmd get_throttled did not finish in 1 seconds");
  g_assert_cmpint (g_get_monotonic_time () - started, <, 10 * G_USEC_PER_SEC);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  ADD ("/firmware/reading", test_reading);
  ADD ("/firmware/what-it-does-not-understand", test_what_it_does_not_understand);
  ADD ("/firmware/failing", test_failing);
  ADD ("/firmware/hanging", test_hanging);
  return g_test_run ();
}
