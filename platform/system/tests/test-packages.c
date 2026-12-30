/* Clearing the downloaded packages, through the fixture's stand-in for
 * apt-get. */

#include "packages.h"
#include "helpers.h"

static char *
apt_calls (Fixture *fixture)
{
  g_autofree char *path = fixture_path (fixture, "apt-calls");
  char *text = NULL;
  if (!g_file_get_contents (path, &text, NULL, NULL))
    return g_strdup ("");
  return text;
}

static void
test_clearing (Fixture *fixture, gconstpointer data)
{
  g_autoptr (GError) error = NULL;
  g_assert_true (system_packages_clear (fixture->config, &error));
  g_assert_no_error (error);
  g_autofree char *calls = apt_calls (fixture);
  g_assert_cmpstr (calls, ==, "noninteractive clean\n");
}

static void
assert_fails (Fixture *fixture, const char *message)
{
  g_autoptr (GError) error = NULL;
  g_assert_false (system_packages_clear (fixture->config, &error));
  g_assert_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED);
  g_assert_cmpstr (error->message, ==, message);
}

/* apt's own words, as they are: Settings knows some of them. */
static void
test_failing (Fixture *fixture, gconstpointer data)
{
  g_autofree char *fails = fixture_path (fixture, "apt-fails");
  write_file (fails, "E: Unable to lock directory /var/cache/apt/archives/\n");
  assert_fails (fixture, "E: Unable to lock directory /var/cache/apt/archives/");
  write_file (fails, "");
  assert_fails (fixture, "apt-get clean failed with exit status 100");
}

static void
test_without_apt (Fixture *fixture, gconstpointer data)
{
  g_autofree char *missing = fixture_path (fixture, "missing");
  fixture_setenv (fixture, "MFRUITOS_SYSTEM_APT_GET", missing);
  g_autofree char *message = g_strdup_printf ("%s is not installed", missing);
  assert_fails (fixture, message);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  ADD ("/packages/clearing", test_clearing);
  ADD ("/packages/failing", test_failing);
  ADD ("/packages/without-apt", test_without_apt);
  return g_test_run ();
}
