/* The clock: which times it takes, and what it says without the system bus.
 * Asking systemd-timedated is tested on a bus by tests/test_system.py. */

#include "clock.h"
#include "helpers.h"

static void
test_times (void)
{
  /* From the first microsecond of 2000 to the last of 2099, in UTC. */
  g_assert_false (system_clock_time_valid (G_MININT64));
  g_assert_false (system_clock_time_valid (0));
  g_assert_false (system_clock_time_valid (G_GINT64_CONSTANT (946684799999999)));
  g_assert_true (system_clock_time_valid (G_GINT64_CONSTANT (946684800000000)));
  g_assert_true (system_clock_time_valid (G_GINT64_CONSTANT (4102444799999999)));
  g_assert_false (system_clock_time_valid (G_GINT64_CONSTANT (4102444800000000)));
  g_assert_false (system_clock_time_valid (G_MAXINT64));
}

static void
test_without_the_bus (Fixture *fixture, gconstpointer data)
{
  g_autoptr (GError) error = NULL;
  gboolean on;
  g_assert_false (system_clock_read_network (fixture->config, &on, &error));
  g_assert_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED);
  g_assert_cmpstr (error->message, ==, "not on the system bus");
  g_clear_error (&error);
  g_assert_false (system_clock_set_network (fixture->config, TRUE, &error));
  g_assert_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/clock/times", test_times);
  g_test_add ("/clock/without-the-bus", Fixture, NULL, fixture_set_up, test_without_the_bus, fixture_tear_down);
  return g_test_run ();
}
