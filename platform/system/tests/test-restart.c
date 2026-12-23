/* RestartNeeded: a setting is listed once it differs from the value it
 * started with, and no longer when it is changed back; the list outlives
 * the service in its file. */

#include "restart.h"
#include "helpers.h"

static GVariant *
v (const char *text)
{
  return g_variant_parse (NULL, text, NULL, NULL, NULL);
}

static char *
names_of (SystemRestart *restart)
{
  g_auto (GStrv) names = system_restart_names (restart);
  return g_strjoinv (" ", names);
}

static void
assert_names (SystemRestart *restart, const char *expected)
{
  g_autofree char *names = names_of (restart);
  g_assert_cmpstr (names, ==, expected);
}

static void
test_listing (Fixture *fixture, gconstpointer data)
{
  g_autoptr (SystemRestart) restart = system_restart_new (fixture->config->restart_file);
  assert_names (restart, "");
  g_autoptr (GVariant) off = v ("false");
  g_autoptr (GVariant) on = v ("true");
  g_autoptr (GVariant) name = v ("'raspberrypi'");
  g_autoptr (GVariant) other = v ("'kitchen'");
  g_autoptr (GVariant) third = v ("'study'");

  /* No change, nothing to list. */
  g_assert_false (system_restart_note (restart, "i2c", off, off));
  g_assert_true (system_restart_note (restart, "spi", off, on));
  g_assert_true (system_restart_note (restart, "i2c", off, on));
  g_assert_true (system_restart_note (restart, "hostname", name, other));
  assert_names (restart, "hostname i2c spi");
  g_assert_true (system_restart_needs (restart, "i2c"));
  g_assert_false (system_restart_needs (restart, "camera"));

  /* Changed again, still not as it started: still listed. */
  g_assert_false (system_restart_note (restart, "hostname", other, third));
  /* Back as it started: no restart needed. */
  g_assert_true (system_restart_note (restart, "i2c", on, off));
  g_assert_true (system_restart_note (restart, "hostname", third, name));
  assert_names (restart, "spi");
  g_assert_false (system_restart_needs (restart, "i2c"));
}

static void
test_kept_in_its_file (Fixture *fixture, gconstpointer data)
{
  g_autoptr (GVariant) off = v ("false");
  g_autoptr (GVariant) on = v ("true");
  g_autoptr (GVariant) name = v ("'rasp\\'berry'");
  g_autoptr (GVariant) other = v ("'kitchen'");
  {
    /* The folder is made when needed. */
    g_autoptr (SystemRestart) restart = system_restart_new (fixture->config->restart_file);
    g_assert_true (system_restart_note (restart, "camera", on, off));
    g_assert_true (system_restart_note (restart, "hostname", name, other));
  }
  g_autofree char *text = read_file (fixture->config->restart_file);
  g_assert_nonnull (strstr (text, "[started-with]\n"));
  g_assert_nonnull (strstr (text, "camera=true\n"));

  g_autoptr (SystemRestart) again = system_restart_new (fixture->config->restart_file);
  assert_names (again, "camera hostname");
  /* The value it started with came back too. */
  g_assert_true (system_restart_note (again, "hostname", other, name));
  assert_names (again, "camera");
  g_autoptr (SystemRestart) third = system_restart_new (fixture->config->restart_file);
  assert_names (third, "camera");
}

static void
test_damaged_file (Fixture *fixture, gconstpointer data)
{
  write_file (fixture->config->restart_file, "[started-with]\ni2c=false\nspi=not a value\n");
  g_test_expect_message ("mfruitos-system", G_LOG_LEVEL_WARNING, "*: spi left out: *");
  g_autoptr (SystemRestart) restart = system_restart_new (fixture->config->restart_file);
  g_test_assert_expected_messages ();
  assert_names (restart, "i2c");

  write_file (fixture->config->restart_file, "not a key file");
  g_test_expect_message ("mfruitos-system", G_LOG_LEVEL_WARNING, "cannot read *");
  g_autoptr (SystemRestart) unread = system_restart_new (fixture->config->restart_file);
  g_test_assert_expected_messages ();
  assert_names (unread, "");
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  ADD ("/restart/listing", test_listing);
  ADD ("/restart/kept-in-its-file", test_kept_in_its_file);
  ADD ("/restart/damaged-file", test_damaged_file);
  return g_test_run ();
}
