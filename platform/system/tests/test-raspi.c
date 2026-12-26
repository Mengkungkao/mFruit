/* Running raspi-config: its output, its failures, the environment it gets,
 * no input, and killing it when it takes too long. The stand-in here is a
 * script written for each test in place of raspi-config. */

#include "raspi.h"
#include "helpers.h"

#include <errno.h>
#include <signal.h>

/* Replaces the stand-in with a script of body. */
static void
script (Fixture *fixture, const char *body)
{
  g_autofree char *text = g_strdup_printf ("#!/bin/sh\n%s\n", body);
  write_file (fixture->command, text);
  g_assert_cmpint (g_chmod (fixture->command, 0755), ==, 0);
}

static void
test_output_and_arguments (Fixture *fixture, gconstpointer data)
{
  script (fixture, "echo \"args: $*\"");
  g_autofree char *out = NULL;
  g_autoptr (GError) error = NULL;
  g_assert_true (system_raspi_run (fixture->config, NULL, (const char *[]) { "do_i2c", "0", NULL }, NULL, &out,
                                   &error));
  g_assert_no_error (error);
  g_assert_cmpstr (out, ==, "args: nonint do_i2c 0\n");
}

static void
test_failure_says_what_failed (Fixture *fixture, gconstpointer data)
{
  g_autoptr (GError) error = NULL;
  script (fixture, "echo partly; echo ' no such thing ' >&2; exit 3");
  g_assert_false (system_raspi_run (fixture->config, NULL, (const char *[]) { "do_spi", "1", NULL }, NULL, NULL,
                                    &error));
  g_assert_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED);
  g_assert_cmpstr (error->message, ==, "raspi-config nonint do_spi 1 failed with exit status 3: no such thing");
  g_clear_error (&error);

  /* Without standard error, its output says why. */
  script (fixture, "echo 'only here'; exit 1");
  g_assert_false (system_raspi_run (fixture->config, NULL, (const char *[]) { "get_x", NULL }, NULL, NULL, &error));
  g_assert_cmpstr (error->message, ==, "raspi-config nonint get_x failed with exit status 1: only here");
  g_clear_error (&error);
  script (fixture, "exit 2");
  g_assert_false (system_raspi_run (fixture->config, NULL, (const char *[]) { "get_x", NULL }, NULL, NULL, &error));
  g_assert_cmpstr (error->message, ==, "raspi-config nonint get_x failed with exit status 2");
  g_clear_error (&error);

  /* Asked for, the status is no error. */
  int status = 0;
  g_autofree char *out = NULL;
  script (fixture, "echo AU; exit 1");
  g_assert_true (system_raspi_run (fixture->config, NULL, (const char *[]) { "get_x", NULL }, &status, &out,
                                   &error));
  g_assert_no_error (error);
  g_assert_cmpint (status, ==, 1);
  g_assert_cmpstr (out, ==, "AU\n");
}

static void
test_missing_raspi_config (Fixture *fixture, gconstpointer data)
{
  g_autofree char *missing = fixture_path (fixture, "no-such-raspi-config");
  fixture_setenv (fixture, "MFRUITOS_SYSTEM_RASPI_CONFIG", missing);
  g_autoptr (GError) error = NULL;
  g_assert_false (system_raspi_run (fixture->config, NULL, (const char *[]) { "get_i2c", NULL }, NULL, NULL,
                                    &error));
  g_assert_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED);
  g_autofree char *expected = g_strdup_printf ("%s is not installed", missing);
  g_assert_cmpstr (error->message, ==, expected);
}

static void
test_environment (Fixture *fixture, gconstpointer data)
{
  /* sudo's variables from the service's own environment never reach
   * raspi-config; the caller's do. */
  fixture->envp = g_environ_setenv (fixture->envp, "SUDO_USER", "intruder", TRUE);
  fixture->envp = g_environ_setenv (fixture->envp, "INTERACTIVE", "True", TRUE);
  fixture->envp = g_environ_setenv (fixture->envp, "LC_ALL", "fr_FR.UTF-8", TRUE);
  fixture_configure (fixture);
  script (fixture, "echo \"${SUDO_USER:-none} ${SUDO_UID:-none} ${SUDO_GID:-none} ${INTERACTIVE:-unset} $LC_ALL\"");
  g_autofree char *out = NULL;
  g_assert_true (system_raspi_run (fixture->config, NULL, (const char *[]) { "get_x", NULL }, NULL, &out, NULL));
  g_assert_cmpstr (out, ==, "none none none unset C.UTF-8\n");
  g_clear_pointer (&out, g_free);

  SystemCaller caller = { 1001, 1002, (char *) "person" };
  g_assert_true (system_raspi_run (fixture->config, &caller, (const char *[]) { "get_x", NULL }, NULL, &out, NULL));
  g_assert_cmpstr (out, ==, "person 1001 1002 unset C.UTF-8\n");
  g_clear_pointer (&out, g_free);

  /* Root, or someone with no name, runs it as root would. */
  SystemCaller root = { 0, 0, NULL };
  g_assert_true (system_raspi_run (fixture->config, &root, (const char *[]) { "get_x", NULL }, NULL, &out, NULL));
  g_assert_cmpstr (out, ==, "none none none unset C.UTF-8\n");
}

static void
test_no_input (Fixture *fixture, gconstpointer data)
{
  /* A dialog that waits for an answer gets none at once. */
  script (fixture, "if read answer; then echo \"read $answer\"; else echo 'no input'; fi");
  g_autofree char *out = NULL;
  g_assert_true (system_raspi_run (fixture->config, NULL, (const char *[]) { "do_x", NULL }, NULL, &out, NULL));
  g_assert_cmpstr (out, ==, "no input\n");
}

static void
test_output_need_not_be_utf8 (Fixture *fixture, gconstpointer data)
{
  script (fixture, "printf 'caf\\351\\n'");
  g_autofree char *out = NULL;
  g_assert_true (system_raspi_run (fixture->config, NULL, (const char *[]) { "get_x", NULL }, NULL, &out, NULL));
  g_assert_true (g_utf8_validate (out, -1, NULL));
  g_assert_true (g_str_has_prefix (out, "caf"));
}

static void
test_too_long_is_killed_with_what_it_started (Fixture *fixture, gconstpointer data)
{
  fixture_setenv (fixture, "MFRUITOS_SYSTEM_TIMEOUT", "1");
  g_autofree char *pids = fixture_path (fixture, "pids");
  g_autofree char *body = g_strdup_printf ("sleep 60 & echo $! > %s; echo $$ >> %s; wait", pids, pids);
  script (fixture, body);
  g_autoptr (GError) error = NULL;
  gint64 began = g_get_monotonic_time ();
  g_assert_false (system_raspi_run (fixture->config, NULL, (const char *[]) { "do_vnc", "0", NULL }, NULL, NULL,
                                    &error));
  g_assert_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED);
  g_assert_cmpstr (error->message, ==, "raspi-config nonint do_vnc 0 did not finish in 1 seconds");
  g_assert_cmpint (g_get_monotonic_time () - began, <, 10 * G_USEC_PER_SEC);

  /* What it started (sleep, as apt-get might be) is killed with it. */
  g_autofree char *text = read_file (pids);
  g_auto (GStrv) lines = g_strsplit (g_strstrip (text), "\n", -1);
  g_assert_cmpuint (g_strv_length (lines), ==, 2);
  for (char **line = lines; *line != NULL; line++)
    {
      pid_t pid = (pid_t) g_ascii_strtoll (*line, NULL, 10);
      gboolean gone = FALSE;
      for (int i = 0; i < 100 && !gone; i++)
        {
          /* A killed child of the script is reaped by init, at once or soon. */
          gone = kill (pid, 0) != 0 && errno == ESRCH;
          if (!gone)
            {
              g_autofree char *stat = g_strdup_printf ("/proc/%d/stat", pid);
              g_autofree char *line_text = NULL;
              gone = g_file_get_contents (stat, &line_text, NULL, NULL) && strstr (line_text, ") Z ") != NULL;
            }
          if (!gone)
            g_usleep (20000);
        }
      g_assert_true (gone);
    }
}

static void
test_flags (Fixture *fixture, gconstpointer data)
{
  gboolean on = FALSE;
  g_autoptr (GError) error = NULL;
  script (fixture, "echo 0");
  g_assert_true (system_raspi_flag (fixture->config, "get_i2c", &on, &error));
  g_assert_true (on);
  script (fixture, "printf '1\\n\\n'");
  g_assert_true (system_raspi_flag (fixture->config, "get_i2c", &on, &error));
  g_assert_false (on);
  g_assert_no_error (error);
  script (fixture, "echo yes");
  g_assert_false (system_raspi_flag (fixture->config, "get_i2c", &on, &error));
  g_assert_cmpstr (error->message, ==, "raspi-config nonint get_i2c printed 'yes', not 0 or 1");
}

/* GetAll reads every setting at once, each in a thread of its own. What one
 * run leaves behind must not be in the way of another: about one run in
 * 40,000 on a busy computer once waited for ever for a main context that was
 * gone, or damaged the memory. To look for that again: RUNS 1500, and six of
 * this test at once. */
#define THREADS 8
#define RUNS 300

static int finished;

static gpointer
run_many (gpointer data)
{
  Fixture *fixture = data;
  const char *const argv[] = { "true", NULL };
  for (int i = 0; i < RUNS; i++)
    {
      g_autoptr (GError) error = NULL;
      g_autofree char *out = NULL;
      g_autofree char *errors = NULL;
      int status = -1;
      g_assert_true (system_run (argv, "true", fixture->config->environ, 60, &status, &out, &errors, &error));
      g_assert_cmpint (status, ==, 0);
      g_atomic_int_inc (&finished);
    }
  return NULL;
}

static void
test_many_at_once (Fixture *fixture, gconstpointer data)
{
  GThread *threads[THREADS];
  g_atomic_int_set (&finished, 0);
  for (int i = 0; i < THREADS; i++)
    threads[i] = g_thread_new ("run", run_many, fixture);
  /* All of them go on, until all are done. */
  int before = -1, now;
  while ((now = g_atomic_int_get (&finished)) < THREADS * RUNS)
    {
      if (now == before)
        g_error ("a run hangs after %d of %d", now, THREADS * RUNS);
      before = now;
      for (int i = 0; i < 100 && g_atomic_int_get (&finished) < THREADS * RUNS; i++)
        g_usleep (50 * 1000);
    }
  for (int i = 0; i < THREADS; i++)
    g_thread_join (threads[i]);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  ADD ("/raspi/output-and-arguments", test_output_and_arguments);
  ADD ("/raspi/failure-says-what-failed", test_failure_says_what_failed);
  ADD ("/raspi/missing-raspi-config", test_missing_raspi_config);
  ADD ("/raspi/environment", test_environment);
  ADD ("/raspi/no-input", test_no_input);
  ADD ("/raspi/output-need-not-be-utf8", test_output_need_not_be_utf8);
  ADD ("/raspi/too-long-is-killed-with-what-it-started", test_too_long_is_killed_with_what_it_started);
  ADD ("/raspi/flags", test_flags);
  ADD ("/raspi/many-at-once", test_many_at_once);
  return g_test_run ();
}
