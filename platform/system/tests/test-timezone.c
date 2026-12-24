/* The time zone: reading it as tzdata and raspi-config leave it, checking
 * names, and the zones to choose from. */

#include "timezone.h"
#include "helpers.h"

static void
relink (Fixture *fixture, const char *target)
{
  g_autofree char *localtime = g_build_filename (fixture->root, "etc", "localtime", NULL);
  g_unlink (localtime);
  if (target != NULL)
    g_assert_cmpint (symlink (target, localtime), ==, 0);
}

static void
assert_reads (Fixture *fixture, const char *expected)
{
  g_autofree char *zone = system_timezone_read (fixture->config);
  g_assert_cmpstr (zone, ==, expected);
}

static void
test_reading (Fixture *fixture, gconstpointer data)
{
  assert_reads (fixture, "Europe/London");
  relink (fixture, "../usr/share/zoneinfo/Australia/Sydney");
  assert_reads (fixture, "Australia/Sydney");
  relink (fixture, "/usr/share/zoneinfo/posix/America/New_York");
  assert_reads (fixture, "America/New_York");
  relink (fixture, "/usr/share/zoneinfo/Etc/GMT+5");
  assert_reads (fixture, "Etc/GMT+5");

  /* Not a link into zoneinfo: /etc/timezone, which raspi-config writes. */
  g_autofree char *timezone = g_build_filename (fixture->root, "etc", "timezone", NULL);
  write_file (timezone, " Pacific/Auckland \nignored\n");
  relink (fixture, "/somewhere/else");
  assert_reads (fixture, "Pacific/Auckland");
  relink (fixture, NULL);
  g_autofree char *localtime = g_build_filename (fixture->root, "etc", "localtime", NULL);
  write_file (localtime, "TZif2 a copy, not a link");
  assert_reads (fixture, "Pacific/Auckland");

  /* Neither: the clock is in UTC. */
  g_unlink (timezone);
  assert_reads (fixture, "Etc/UTC");
  write_file (timezone, "\n");
  assert_reads (fixture, "Etc/UTC");
}

static void
test_valid_names (Fixture *fixture, gconstpointer data)
{
  fixture_zone (fixture, "America/Argentina/Buenos_Aires");
  fixture_zone (fixture, "Etc/GMT-14");
  fixture_zone (fixture, "posix/Europe/London");
  fixture_zone (fixture, "right/Europe/London");
  g_autofree char *not_compiled = g_build_filename (fixture->root, "usr/share/zoneinfo/iso3166.tab", NULL);
  write_file (not_compiled, "# ISO 3166 alpha-2 country codes\nAU\tAustralia\n");
  g_autofree char *passwd = g_build_filename (fixture->root, "etc/passwd", NULL);
  write_file (passwd, "TZif pretending\n");

  const char *good[] = { "Europe/London", "Australia/Sydney", "Etc/UTC", "America/Argentina/Buenos_Aires",
                         "Etc/GMT-14", NULL };
  for (const char * const *name = good; *name != NULL; name++)
    g_assert_true (system_timezone_valid (fixture->config, *name));
  const char *bad[] = { "", "Europe", "Europe/", "/Europe/London", "Europe//London", "Mars/Olympus",
                        "../../etc/passwd", "Europe/../../../etc/passwd", "./Europe/London", "iso3166.tab",
                        "posix/Europe/London", "right/Europe/London", "Europe/London ", "Europe\\London",
                        "Europe/London\n", NULL };
  for (const char * const *name = bad; *name != NULL; name++)
    g_assert_false (system_timezone_valid (fixture->config, *name));
  g_autofree char *long_name = g_strnfill (300, 'a');
  g_assert_false (system_timezone_valid (fixture->config, long_name));
}

static void
test_zones_to_choose_from (Fixture *fixture, gconstpointer data)
{
  g_autoptr (GError) error = NULL;
  g_assert_null (system_timezones (fixture->config, &error));
  g_assert_error (error, G_FILE_ERROR, G_FILE_ERROR_NOENT);
  g_clear_error (&error);

  g_autofree char *tab = g_build_filename (fixture->root, "usr/share/zoneinfo/zone1970.tab", NULL);
  write_file (tab, "# tzdb timezone descriptions\n"
                   "#\n"
                   "#codes\tcoordinates\tTZ\tcomments\n"
                   "GB,GG,IM,JE\t+513030-0000731\tEurope/London\n"
                   "AU\t-3352+15113\tAustralia/Sydney\tNew South Wales (most areas)\n"
                   "AQ\t-7750+16636\tAntarctica/McMurdo\tNew Zealand time - McMurdo, South Pole\n"
                   "\n"
                   "broken line\n");
  g_auto (GStrv) zones = system_timezones (fixture->config, &error);
  g_assert_no_error (error);
  g_autofree char *joined = g_strjoinv (" ", zones);
  g_assert_cmpstr (joined, ==, "Antarctica/McMurdo Australia/Sydney Etc/UTC Europe/London");
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  ADD ("/timezone/reading", test_reading);
  ADD ("/timezone/valid-names", test_valid_names);
  ADD ("/timezone/zones-to-choose-from", test_zones_to_choose_from);
  return g_test_run ();
}
