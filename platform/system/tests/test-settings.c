/* The settings: the table, checking values, and reading and changing them
 * through the raspi-config stand-in (raspi-config.sh), as raspi.py did. */

#include "settings.h"
#include "helpers.h"

static GVariant *
read_ok (Fixture *fixture, const char *name)
{
  g_autoptr (GError) error = NULL;
  GVariant *value = system_setting_read (fixture->config, system_setting_find (name), &error);
  g_assert_no_error (error);
  g_assert_nonnull (value);
  return value;
}

static char *
read_shown (Fixture *fixture, const char *name)
{
  g_autoptr (GVariant) value = read_ok (fixture, name);
  return system_setting_show (value);
}

/* Changes name to the value in GVariant text, after checking it as the
 * service does; returns "before -> after", or the error's message. */
static char *
change (Fixture *fixture, const SystemCaller *caller, const char *name, const char *text)
{
  const SystemSetting *setting = system_setting_find (name);
  g_autoptr (GVariant) given = g_variant_parse (NULL, text, NULL, NULL, NULL);
  g_assert_nonnull (given);
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) value = system_setting_check (fixture->config, setting, given, &error);
  g_assert_no_error (error);
  g_autoptr (GVariant) before = NULL;
  g_autoptr (GVariant) after = NULL;
  if (!system_setting_write (fixture->config, caller, setting, value, &before, &after, &error))
    {
      g_assert_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED);
      g_assert_null (before);
      return g_strdup (error->message);
    }
  g_autofree char *was = system_setting_show (before);
  g_autofree char *now = system_setting_show (after);
  return g_strdup_printf ("%s -> %s", was, now);
}

/* The do_* calls since the last forget_calls, one per line, without the
 * SUDO_USER and nonint. */
static char *
changes (Fixture *fixture)
{
  g_autofree char *calls = fixture_calls (fixture);
  g_auto (GStrv) lines = g_strsplit (calls, "\n", -1);
  g_autoptr (GString) found = g_string_new (NULL);
  for (char **line = lines; *line != NULL; line++)
    {
      const char *call = strstr (*line, " nonint ");
      if (call != NULL && g_str_has_prefix (call + strlen (" nonint "), "do_"))
        g_string_append_printf (found, "%s%s", found->len > 0 ? "; " : "", call + strlen (" nonint "));
    }
  return g_strdup (found->str);
}

static void
test_table (void)
{
  gsize n;
  const SystemSetting *settings = system_settings (&n);
  g_assert_cmpuint (n, ==, 14);
  g_autoptr (GString) names = g_string_new (NULL);
  for (gsize i = 0; i < n; i++)
    g_string_append_printf (names, "%s%s", i > 0 ? " " : "", settings[i].name);
  g_assert_cmpstr (names->str, ==, "hostname timezone networkTime keyboardLayout i2c spi serial camera ssh vnc bootTo autologin "
                   "panelRotation wifiCountry");

  g_assert_null (system_setting_find ("boot"));
  g_assert_null (system_setting_find ("wifi-country"));
  const struct {
    const char *name, *type, *action;
    gboolean restart;
  } expected[] = {
    { "hostname", "s", "org.mfruitos.system1.set-hostname", TRUE },
    { "timezone", "s", "org.mfruitos.system1.set-timezone", FALSE },
    { "networkTime", "b", "org.mfruitos.system1.set-time", FALSE },
    /* The login screen reads it the next time it shows. */
    { "keyboardLayout", "s", "org.mfruitos.system1.set-keyboard", FALSE },
    { "i2c", "b", "org.mfruitos.system1.raspberry-pi", TRUE },
    { "spi", "b", "org.mfruitos.system1.raspberry-pi", TRUE },
    { "serial", "s", "org.mfruitos.system1.raspberry-pi", TRUE },
    { "camera", "b", "org.mfruitos.system1.raspberry-pi", TRUE },
    { "ssh", "b", "org.mfruitos.system1.raspberry-pi", FALSE },
    { "vnc", "b", "org.mfruitos.system1.raspberry-pi", FALSE },
    /* They matter the next time the computer starts: nothing to restart
     * for now. */
    { "bootTo", "s", "org.mfruitos.system1.raspberry-pi", FALSE },
    { "autologin", "s", "org.mfruitos.system1.raspberry-pi", FALSE },
    { "panelRotation", "s", "org.mfruitos.system1.raspberry-pi", FALSE },
    { "wifiCountry", "s", "org.mfruitos.system1.raspberry-pi", FALSE },
  };
  for (gsize i = 0; i < G_N_ELEMENTS (expected); i++)
    {
      const SystemSetting *setting = system_setting_find (expected[i].name);
      g_assert_nonnull (setting);
      g_assert_cmpstr (g_variant_type_peek_string (system_setting_type (setting)), ==, expected[i].type);
      g_assert_cmpstr (setting->action, ==, expected[i].action);
      g_assert_cmpint (setting->restart, ==, expected[i].restart);
    }
}

/* The value text checked as name: "ok <value>" or the error's message. */
static char *
check (Fixture *fixture, const char *name, const char *text)
{
  g_autoptr (GVariant) given = g_variant_parse (NULL, text, NULL, NULL, NULL);
  g_assert_nonnull (given);
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) value = system_setting_check (fixture->config, system_setting_find (name), given, &error);
  if (value == NULL)
    {
      g_assert_error (error, SYSTEM_ERROR, SYSTEM_ERROR_INVALID);
      return g_strdup (error->message);
    }
  g_autofree char *printed = g_variant_print (value, FALSE);
  return g_strdup_printf ("ok %s", printed);
}

static void
assert_checks (Fixture *fixture, const char *name, const char *text, const char *expected)
{
  g_autofree char *got = check (fixture, name, text);
  g_assert_cmpstr (got, ==, expected);
}

static void
test_checking (Fixture *fixture, gconstpointer data)
{
  assert_checks (fixture, "i2c", "true", "ok true");
  assert_checks (fixture, "i2c", "'on'", "i2c takes a value of type b, not s");
  assert_checks (fixture, "ssh", "uint32 1", "ssh takes a value of type b, not u");
  assert_checks (fixture, "hostname", "true", "hostname takes a value of type s, not b");

  for (const char * const *mode = (const char * const[]) { "off", "port", "console", NULL }; *mode; mode++)
    {
      g_autofree char *text = g_strdup_printf ("'%s'", *mode);
      g_autofree char *ok = g_strdup_printf ("ok '%s'", *mode);
      assert_checks (fixture, "serial", text, ok);
    }
  assert_checks (fixture, "serial", "'on'", "the serial port is \"off\", \"port\" or \"console\", not 'on'");

  assert_checks (fixture, "wifiCountry", "'au'", "ok 'AU'");
  assert_checks (fixture, "wifiCountry", "'GB'", "ok 'GB'");
  for (const char * const *bad = (const char * const[]) { "", "A", "AUS", "1A", "É" "A", NULL }; *bad; bad++)
    {
      g_autofree char *text = g_strdup_printf ("'%s'", *bad);
      g_autofree char *message = g_strdup_printf ("a Wi-Fi country is a two-letter ISO 3166 code, not '%s'", *bad);
      assert_checks (fixture, "wifiCountry", text, message);
    }

  const char *good_names[] = { "a", "pi", "my-pi-4", "Pi4B", "0zero", NULL };
  for (const char * const *name = good_names; *name; name++)
    {
      g_autofree char *text = g_strdup_printf ("'%s'", *name);
      g_autofree char *ok = g_strdup_printf ("ok '%s'", *name);
      assert_checks (fixture, "hostname", text, ok);
    }
  g_autofree char *long_name = g_strnfill (64, 'a');
  g_autofree char *longest = g_strnfill (63, 'a');
  const char *bad_names[] = { "", "-pi", "pi-", "my pi", "my_pi", "pi.local", "pi;reboot", "pi/s", long_name,
                              NULL };
  for (const char * const *name = bad_names; *name; name++)
    {
      g_autofree char *text = g_strdup_printf ("'%s'", *name);
      g_autofree char *message = g_strdup_printf ("'%s' is not a hostname: use 1 to 63 letters, digits and hyphens, "
                                                  "not starting or ending with a hyphen", *name);
      assert_checks (fixture, "hostname", text, message);
    }
  g_autofree char *text = g_strdup_printf ("'%s'", longest);
  g_autofree char *ok = g_strdup_printf ("ok '%s'", longest);
  assert_checks (fixture, "hostname", text, ok);

  assert_checks (fixture, "timezone", "'Australia/Sydney'", "ok 'Australia/Sydney'");
  assert_checks (fixture, "timezone", "'Mars/Olympus'", "'Mars/Olympus' is not a time zone");

  assert_checks (fixture, "bootTo", "'desktop'", "ok 'desktop'");
  assert_checks (fixture, "bootTo", "'console'", "ok 'console'");
  assert_checks (fixture, "bootTo", "'B2'", "the computer starts to the \"desktop\" or the \"console\", not 'B2'");

  /* Nobody, or a person who can log in: not a system account, root, one
   * without a shell, or anything that is not a name. */
  assert_checks (fixture, "autologin", "''", "ok ''");
  assert_checks (fixture, "autologin", "'ann'", "ok 'ann'");
  assert_checks (fixture, "autologin", "'bob.b-2'", "ok 'bob.b-2'");
  const char *nobody[] = { "root", "_greetd", "guest", "nologin", "old", "zed", "ann --login-program /bin/sh", "ann\\n",
                           "-a", "0", NULL };
  for (const char * const *name = nobody; *name; name++)
    {
      g_autofree char *given = g_strdup_printf ("'%s'", *name);
      g_autofree char *got = check (fixture, "autologin", given);
      g_assert_true (g_str_has_suffix (got, "is not a person who can log in"));
    }
}

static void
test_reading (Fixture *fixture, gconstpointer data)
{
  const char *expected[][2] = {
    { "hostname", "raspberrypi" }, { "timezone", "Europe/London" }, { "keyboardLayout", "us" }, { "i2c", "off" }, { "spi", "off" },
    /* A console in cmdline.txt with the port off is off. */
    { "serial", "off" }, { "camera", "on" }, { "ssh", "on" }, { "vnc", "off" },
    { "autologin", "not set" }, { "panelRotation", "0" }, { "wifiCountry", "not set" },
  };
  for (gsize i = 0; i < G_N_ELEMENTS (expected); i++)
    {
      g_autofree char *shown = read_shown (fixture, expected[i][0]);
      g_assert_cmpstr (shown, ==, expected[i][1]);
    }
  g_autoptr (GVariant) country = read_ok (fixture, "wifiCountry");
  g_assert_cmpstr (g_variant_get_string (country, NULL), ==, "");

  fixture_state (fixture, "serial_hw", "0\n");
  g_autofree char *console = read_shown (fixture, "serial");
  g_assert_cmpstr (console, ==, "console");
  fixture_state (fixture, "serial_cons", "1\n");
  g_autofree char *port = read_shown (fixture, "serial");
  g_assert_cmpstr (port, ==, "port");
  fixture_state (fixture, "wifi_country", "GB\n");
  g_autofree char *gb = read_shown (fixture, "wifiCountry");
  g_assert_cmpstr (gb, ==, "GB");

  /* Reading runs as no one in particular, and changes nothing. */
  g_autofree char *calls = fixture_calls (fixture);
  g_auto (GStrv) lines = g_strsplit (g_strstrip (calls), "\n", -1);
  g_assert_cmpuint (g_strv_length (lines), >, 9);
  for (char **line = lines; *line != NULL; line++)
    g_assert_true (g_str_has_prefix (*line, "- nonint get_"));
}

static void
test_reading_fails (Fixture *fixture, gconstpointer data)
{
  g_autoptr (GError) error = NULL;
  fixture_state (fixture, "print-get_spi", "maybe\n");
  g_assert_null (system_setting_read (fixture->config, system_setting_find ("spi"), &error));
  g_assert_cmpstr (error->message, ==, "raspi-config nonint get_spi printed 'maybe', not 0 or 1");
  g_clear_error (&error);

  /* get_wifi_country ends with 1 when no country is set, whatever else
   * it says; with any other status, it failed. */
  fixture_state (fixture, "fail-get_wifi_country", "command failed: No such file or directory (-2)");
  g_autofree char *none = read_shown (fixture, "wifiCountry");
  g_assert_cmpstr (none, ==, "not set");
  write_file (fixture->command, "#!/bin/sh\necho 'iw: not found' >&2; exit 127\n");
  g_assert_cmpint (g_chmod (fixture->command, 0755), ==, 0);
  g_assert_null (system_setting_read (fixture->config, system_setting_find ("wifiCountry"), &error));
  g_assert_cmpstr (error->message, ==, "raspi-config nonint get_wifi_country failed with exit status 127");
}

static void
test_changing_a_flag (Fixture *fixture, gconstpointer data)
{
  g_autofree char *on = change (fixture, NULL, "i2c", "true");
  g_assert_cmpstr (on, ==, "off -> on");
  g_autofree char *done = changes (fixture);
  g_assert_cmpstr (done, ==, "do_i2c 0");
  g_autofree char *now = read_shown (fixture, "i2c");
  g_assert_cmpstr (now, ==, "on");

  /* Already so: raspi-config changes nothing. */
  fixture_forget_calls (fixture);
  g_autofree char *again = change (fixture, NULL, "i2c", "true");
  g_assert_cmpstr (again, ==, "on -> on");
  g_autofree char *none = changes (fixture);
  g_assert_cmpstr (none, ==, "");

  g_autofree char *off = change (fixture, NULL, "ssh", "false");
  g_assert_cmpstr (off, ==, "on -> off");
  g_autofree char *ssh = changes (fixture);
  g_assert_cmpstr (ssh, ==, "do_ssh 1");
}

static void
test_changing_runs_as_the_caller (Fixture *fixture, gconstpointer data)
{
  SystemCaller caller = { 1001, 1001, (char *) "person" };
  g_autofree char *done = change (fixture, &caller, "vnc", "true");
  g_assert_cmpstr (done, ==, "off -> on");
  g_autofree char *calls = fixture_calls (fixture);
  g_assert_nonnull (strstr (calls, "person nonint do_vnc 0\n"));
  /* Reading, before and after, as no one in particular. */
  g_assert_nonnull (strstr (calls, "- nonint get_vnc\n"));
}

static void
test_turning_vnc_on_installs_the_server (Fixture *fixture, gconstpointer data)
{
  g_autofree char *wayvnc = fixture_path (fixture, "root/usr/bin/wayvnc");
  g_autofree char *apt_calls = fixture_path (fixture, "apt-calls");
  /* Installed: apt-get is not needed. */
  g_autofree char *on = change (fixture, NULL, "vnc", "true");
  g_assert_cmpstr (on, ==, "off -> on");
  g_autofree char *off = change (fixture, NULL, "vnc", "false");
  g_assert_cmpstr (off, ==, "on -> off");
  g_assert_false (g_file_test (apt_calls, G_FILE_TEST_EXISTS));

  /* Missing: turning VNC off needs no server; on installs it first. */
  g_unlink (wayvnc);
  fixture_forget_calls (fixture);
  g_autofree char *still = change (fixture, NULL, "vnc", "false");
  g_assert_cmpstr (still, ==, "off -> off");
  g_assert_false (g_file_test (apt_calls, G_FILE_TEST_EXISTS));
  g_autofree char *installed = change (fixture, NULL, "vnc", "true");
  g_assert_cmpstr (installed, ==, "off -> on");
  g_autofree char *apt = read_file (apt_calls);
  g_assert_cmpstr (apt, ==, "noninteractive -y -o DPkg::Lock::Timeout=120 install wayvnc\n");
  g_autofree char *done = changes (fixture);
  g_assert_cmpstr (done, ==, "do_vnc 0");

  /* apt-get fails, without a network, say: VNC stays off. */
  fixture_state (fixture, "vnc", "1\n");
  g_unlink (wayvnc);
  g_autofree char *fails = fixture_path (fixture, "apt-fails");
  write_file (fails, "E: Unable to locate package wayvnc\n");
  fixture_forget_calls (fixture);
  g_autofree char *failed = change (fixture, NULL, "vnc", "true");
  g_assert_cmpstr (failed, ==, "VNC needs the package wayvnc, which could not be installed: "
                               "E: Unable to locate package wayvnc");
  g_autofree char *none = changes (fixture);
  g_assert_cmpstr (none, ==, "");
}

static void
test_changing_the_serial_port (Fixture *fixture, gconstpointer data)
{
  /* As raspi-config's menu does: the console, then the port. */
  g_autofree char *console = change (fixture, NULL, "serial", "'console'");
  g_assert_cmpstr (console, ==, "off -> console");
  g_autofree char *first = changes (fixture);
  g_assert_cmpstr (first, ==, "do_serial_hw 0");

  fixture_forget_calls (fixture);
  g_autofree char *port = change (fixture, NULL, "serial", "'port'");
  g_assert_cmpstr (port, ==, "console -> port");
  g_autofree char *second = changes (fixture);
  g_assert_cmpstr (second, ==, "do_serial_cons 1");

  fixture_forget_calls (fixture);
  g_autofree char *off = change (fixture, NULL, "serial", "'off'");
  g_assert_cmpstr (off, ==, "port -> off");
  g_autofree char *third = changes (fixture);
  g_assert_cmpstr (third, ==, "do_serial_hw 1");

  fixture_forget_calls (fixture);
  g_autofree char *back = change (fixture, NULL, "serial", "'console'");
  g_assert_cmpstr (back, ==, "off -> console");
  g_autofree char *fourth = changes (fixture);
  g_assert_cmpstr (fourth, ==, "do_serial_cons 0; do_serial_hw 0");
}

static void
test_changing_strings (Fixture *fixture, gconstpointer data)
{
  g_autofree char *country = change (fixture, NULL, "wifiCountry", "'au'");
  g_assert_cmpstr (country, ==, "not set -> AU");
  g_autofree char *name = change (fixture, NULL, "hostname", "'kitchen-pi'");
  g_assert_cmpstr (name, ==, "raspberrypi -> kitchen-pi");
  g_autofree char *zone = change (fixture, NULL, "timezone", "'Australia/Sydney'");
  g_assert_cmpstr (zone, ==, "Europe/London -> Australia/Sydney");
  g_autofree char *who = change (fixture, NULL, "autologin", "'ann'");
  g_assert_cmpstr (who, ==, "not set -> ann");
  g_autofree char *done = changes (fixture);
  g_assert_cmpstr (done, ==, "do_wifi_country AU; do_hostname kitchen-pi; do_change_timezone Australia/Sydney; "
                             "do_autologin 1");
  g_autofree char *etc_timezone = g_build_filename (fixture->root, "etc", "timezone", NULL);
  g_autofree char *written = read_file (etc_timezone);
  g_assert_cmpstr (written, ==, "Australia/Sydney\n");
}

static void
test_changing_fails (Fixture *fixture, gconstpointer data)
{
  fixture_state (fixture, "fail-do_spi", "dtparam: cannot write config.txt");
  g_autofree char *failed = change (fixture, NULL, "spi", "true");
  g_assert_cmpstr (failed, ==, "raspi-config nonint do_spi 0 failed with exit status 1: dtparam: cannot write "
                               "config.txt");

  /* raspi-config ran, but nothing changed. */
  fixture_state (fixture, "ignore-do_i2c", "");
  g_autofree char *ignored = change (fixture, NULL, "i2c", "true");
  g_assert_cmpstr (ignored, ==, "raspi-config ran, but I2C is still off");
  fixture_state (fixture, "ignore-do_serial_hw", "");
  g_autofree char *serial = change (fixture, NULL, "serial", "'port'");
  g_assert_cmpstr (serial, ==, "raspi-config ran, but the serial port is still off");
  fixture_state (fixture, "ignore-do_hostname", "");
  g_autofree char *name = change (fixture, NULL, "hostname", "'other'");
  g_assert_cmpstr (name, ==, "raspi-config ran, but the hostname is 'raspberrypi'");
  fixture_state (fixture, "ignore-do_change_timezone", "");
  g_autofree char *zone = change (fixture, NULL, "timezone", "'Etc/UTC'");
  g_assert_cmpstr (zone, ==, "raspi-config ran, but the time zone is 'Europe/London'");

  fixture_state (fixture, "fail-do_wifi_country", "unknown country");
  g_autofree char *country = change (fixture, NULL, "wifiCountry", "'XX'");
  g_assert_cmpstr (country, ==, "raspi-config did not take XX as a Wi-Fi country: raspi-config nonint "
                                "do_wifi_country XX failed with exit status 1: unknown country");
  fixture_state (fixture, "ignore-do_wifi_country", "");
  g_autofree char *fail_country = g_build_filename (fixture->state, "fail-do_wifi_country", NULL);
  g_unlink (fail_country);
  g_autofree char *ignored_country = change (fixture, NULL, "wifiCountry", "'NZ'");
  g_assert_cmpstr (ignored_country, ==, "raspi-config ran, but the Wi-Fi country is still not set");

  /* Reading fails before anything changes. */
  fixture_forget_calls (fixture);
  fixture_state (fixture, "fail-get_camera", "no config.txt");
  g_autofree char *camera = change (fixture, NULL, "camera", "false");
  g_assert_cmpstr (camera, ==, "raspi-config nonint get_camera failed with exit status 1: no config.txt");
  g_autofree char *none = changes (fixture);
  g_assert_cmpstr (none, ==, "");
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/settings/table", test_table);
  ADD ("/settings/checking", test_checking);
  ADD ("/settings/reading", test_reading);
  ADD ("/settings/reading-fails", test_reading_fails);
  ADD ("/settings/changing-a-flag", test_changing_a_flag);
  ADD ("/settings/changing-runs-as-the-caller", test_changing_runs_as_the_caller);
  ADD ("/settings/turning-vnc-on-installs-the-server", test_turning_vnc_on_installs_the_server);
  ADD ("/settings/changing-the-serial-port", test_changing_the_serial_port);
  ADD ("/settings/changing-strings", test_changing_strings);
  ADD ("/settings/changing-fails", test_changing_fails);
  return g_test_run ();
}
