/* Helpers for the unit tests: a folder made for each test and taken away
 * after it, with the raspi-config stand-in (raspi-config.sh) and its state,
 * a root for the time zone's files, and a configuration that uses them. */
#pragma once

#include "config.h"

#include <glib.h>
#include <glib/gstdio.h>

#include <string.h>
#include <unistd.h>

static inline void
remove_tree (const char *path)
{
  if (g_file_test (path, G_FILE_TEST_IS_DIR) && !g_file_test (path, G_FILE_TEST_IS_SYMLINK))
    {
      g_chmod (path, 0700);
      g_autoptr (GDir) dir = g_dir_open (path, 0, NULL);
      const char *name;
      while (dir != NULL && (name = g_dir_read_name (dir)) != NULL)
        {
          g_autofree char *inner = g_build_filename (path, name, NULL);
          remove_tree (inner);
        }
      g_rmdir (path);
    }
  else
    g_unlink (path);
}

/* Writes text to path, making its folders. */
static inline void
write_file (const char *path, const char *text)
{
  g_autofree char *folder = g_path_get_dirname (path);
  g_assert_cmpint (g_mkdir_with_parents (folder, 0755), ==, 0);
  g_autoptr (GError) error = NULL;
  g_file_set_contents (path, text, -1, &error);
  g_assert_no_error (error);
}

static inline char *
read_file (const char *path)
{
  char *text = NULL;
  g_autoptr (GError) error = NULL;
  g_file_get_contents (path, &text, NULL, &error);
  g_assert_no_error (error);
  return text;
}

typedef struct {
  char *dir;
  char *state;     /* the stand-in's state */
  char *root;      /* MFRUITOS_SYSTEM_ROOT */
  char *command;   /* the stand-in */
  char **envp;
  SystemConfig *config;
} Fixture;

/* A file in the fixture's folder. */
static inline char *
fixture_path (Fixture *fixture, const char *relative)
{
  return g_build_filename (fixture->dir, relative, NULL);
}

/* Sets the stand-in's state file name to text. */
static inline void
fixture_state (Fixture *fixture, const char *name, const char *text)
{
  g_autofree char *path = g_build_filename (fixture->state, name, NULL);
  write_file (path, text);
}

/* The stand-in's calls, one per line: SUDO_USER, then the arguments. */
static inline char *
fixture_calls (Fixture *fixture)
{
  g_autofree char *path = fixture_path (fixture, "calls");
  char *text = NULL;
  if (!g_file_get_contents (path, &text, NULL, NULL))
    return g_strdup ("");
  return text;
}

static inline void
fixture_forget_calls (Fixture *fixture)
{
  g_autofree char *path = fixture_path (fixture, "calls");
  g_unlink (path);
}

/* A compiled time zone file: it starts with TZif. */
static inline void
fixture_zone (Fixture *fixture, const char *name)
{
  g_autofree char *path = g_build_filename (fixture->root, "usr/share/zoneinfo", name, NULL);
  write_file (path, "TZif2\n");
}

/* Makes the configuration again, from the environment as it is now. */
static inline void
fixture_configure (Fixture *fixture)
{
  g_clear_pointer (&fixture->config, system_config_free);
  fixture->config = system_config_new ((const char * const *) fixture->envp);
}

static inline void
fixture_setenv (Fixture *fixture, const char *name, const char *value)
{
  fixture->envp = g_environ_setenv (fixture->envp, name, value, TRUE);
  fixture_configure (fixture);
}

static inline void
fixture_set_up (Fixture *fixture, gconstpointer data)
{
  g_autoptr (GError) error = NULL;
  fixture->dir = g_dir_make_tmp ("mfruitos-system-test-XXXXXX", &error);
  g_assert_no_error (error);
  fixture->state = fixture_path (fixture, "state");
  fixture->root = fixture_path (fixture, "root");
  fixture->command = fixture_path (fixture, "raspi-config");
  g_autofree char *script = read_file (SOURCE_DIR "/tests/raspi-config.sh");
  write_file (fixture->command, script);
  g_assert_cmpint (g_chmod (fixture->command, 0755), ==, 0);

  /* A Pi as Raspberry Pi OS leaves it. */
  const char *const state[][2] = {
    { "i2c", "1" }, { "spi", "1" }, { "serial_hw", "1" }, { "serial_cons", "0" }, { "camera", "0" },
    { "ssh", "0" }, { "vnc", "1" }, { "hostname", "raspberrypi" }, { "wifi_country", "" },
  };
  for (gsize i = 0; i < G_N_ELEMENTS (state); i++)
    fixture_state (fixture, state[i][0], state[i][1]);
  g_autofree char *etc = g_build_filename (fixture->root, "etc", NULL);
  g_assert_cmpint (g_mkdir_with_parents (etc, 0755), ==, 0);
  fixture_zone (fixture, "Europe/London");
  fixture_zone (fixture, "Australia/Sydney");
  fixture_zone (fixture, "Etc/UTC");
  g_autofree char *passwd = g_build_filename (etc, "passwd", NULL);
  write_file (passwd, "root:x:0:0:root:/root:/bin/bash\n"
                      "_greetd:x:990:990::/var/lib/greetd:/usr/sbin/nologin\n"
                      "ann:x:1000:1000:Ann,,,:/home/ann:/bin/bash\n"
                      "bob.b-2:x:1001:1001::/home/bob:/usr/bin/zsh\n"
                      "guest:x:1002:1002::/home/guest:/usr/sbin/nologin\n"
                      "old:x:1003:1003::/home/old:/bin/false\n"
                      "nobody:x:65534:65534:nobody:/nonexistent:/bin/sh\n");
  g_autofree char *localtime = g_build_filename (etc, "localtime", NULL);
  g_assert_cmpint (symlink ("/usr/share/zoneinfo/Europe/London", localtime), ==, 0);

  /* A desktop has wayvnc; apt-get's stand-in installs it when it is
   * missing, and notes how it was called. */
  g_autofree char *wayvnc = g_build_filename (fixture->root, "usr/bin/wayvnc", NULL);
  write_file (wayvnc, "");
  g_autofree char *apt_get = fixture_path (fixture, "apt-get");
  write_file (apt_get, "#!/bin/sh\n"
                       "here=$(dirname \"$0\")\n"
                       "echo \"${DEBIAN_FRONTEND:-} $*\" >>\"$here/apt-calls\"\n"
                       "if [ -e \"$here/apt-fails\" ]; then cat \"$here/apt-fails\" >&2; exit 100; fi\n"
                       ": >\"$MFRUITOS_SYSTEM_ROOT/usr/bin/wayvnc\"\n");
  g_assert_cmpint (g_chmod (apt_get, 0755), ==, 0);

  fixture->envp = g_get_environ ();
  fixture->envp = g_environ_setenv (fixture->envp, "MFRUITOS_SYSTEM_APT_GET", apt_get, TRUE);
  fixture->envp = g_environ_setenv (fixture->envp, "MFRUITOS_SYSTEM_RASPI_CONFIG", fixture->command, TRUE);
  fixture->envp = g_environ_setenv (fixture->envp, "MFRUITOS_SYSTEM_ROOT", fixture->root, TRUE);
  g_autofree char *runtime = fixture_path (fixture, "run");
  fixture->envp = g_environ_setenv (fixture->envp, "RUNTIME_DIRECTORY", runtime, TRUE);
  fixture->envp = g_environ_unsetenv (fixture->envp, "MFRUITOS_SYSTEM_TIMEOUT");
  fixture_configure (fixture);
}

static inline void
fixture_tear_down (Fixture *fixture, gconstpointer data)
{
  remove_tree (fixture->dir);
  g_free (fixture->dir);
  g_free (fixture->state);
  g_free (fixture->root);
  g_free (fixture->command);
  g_strfreev (fixture->envp);
  g_clear_pointer (&fixture->config, system_config_free);
}

#define ADD(path, test) g_test_add (path, Fixture, NULL, fixture_set_up, test, fixture_tear_down)
