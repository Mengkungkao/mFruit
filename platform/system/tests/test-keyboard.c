/* The keyboard layout for the login screen: two lines of
 * /etc/default/keyboard, and nothing else there may change. */

#include "keyboard.h"
#include "helpers.h"

#include <sys/stat.h>

#define KEYBOARD "root/etc/default/keyboard"
#define LAYOUTS "root/usr/share/X11/xkb/rules/evdev.lst"
#define START "# Made by hand\n\nXKBMODEL=\"pc105\"\nXKBLAYOUT=\"gb\"\nXKBVARIANT=\"\"\nXKBOPTIONS=\"ctrl:nocaps\"\n\nBACKSPACE=\"guess\"\n"
#define LIST \
  "! model\n  us              No layout\n\n! layout\n  us              English (US)\n  au              English (Australian)\n" \
  "\n! variant\n  dvorak          us: English (Dvorak)\n  bepo            fr: French (BEPO)\n\n! option\n  caps  Caps Lock\n"

static void
assert_layout (Fixture *fixture, const char *expected)
{
  g_autoptr (GError) error = NULL;
  g_autofree char *layout = system_keyboard_read (fixture->config, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (layout, ==, expected);
}

static void
assert_reads (Fixture *fixture, const char *text, const char *expected)
{
  g_autofree char *path = fixture_path (fixture, KEYBOARD);
  write_file (path, text);
  assert_layout (fixture, expected);
}

static void
test_read (Fixture *fixture, gconstpointer data)
{
  /* No such file, and one that says nothing. */
  assert_layout (fixture, "us");
  assert_reads (fixture, "XKBMODEL=\"pc105\"\n", "us");
  assert_reads (fixture, START, "gb");
  assert_reads (fixture, "XKBLAYOUT=us\nXKBVARIANT='dvorak'\n", "us+dvorak");
  /* The first of several, with its own variant. */
  assert_reads (fixture, "XKBLAYOUT=\"us,ru\"\nXKBVARIANT=\",phonetic\"\n", "us");
  assert_reads (fixture, "#XKBLAYOUT=\"de\"\nXKBLAYOUT=\"fr\"\n", "fr");
}

static void
assert_text (const char *text, const char *layout, const char *expected)
{
  g_autofree char *changed = system_keyboard_text (text, layout);
  g_assert_cmpstr (changed, ==, expected);
}

static void
test_text (Fixture *fixture, gconstpointer data)
{
  assert_text (START, "us+dvorak",
               "# Made by hand\n\nXKBMODEL=\"pc105\"\nXKBLAYOUT=\"us\"\nXKBVARIANT=\"dvorak\"\n"
               "XKBOPTIONS=\"ctrl:nocaps\"\n\nBACKSPACE=\"guess\"\n");
  assert_text ("", "au", "XKBLAYOUT=\"au\"\nXKBVARIANT=\"\"\n");
  assert_text ("XKBLAYOUT=us,ru\nXKBVARIANT=,\nlast", "au", "XKBLAYOUT=\"au\"\nXKBVARIANT=\"\"\nlast\n");
}

static void
test_valid (Fixture *fixture, gconstpointer data)
{
  /* Without the list nothing is known to be one. */
  g_assert_false (system_keyboard_valid (fixture->config, "us"));
  g_autofree char *path = fixture_path (fixture, LAYOUTS);
  write_file (path, LIST);
  const char *good[] = { "us", "au", "us+dvorak" };
  for (gsize i = 0; i < G_N_ELEMENTS (good); i++)
    g_assert_true (system_keyboard_valid (fixture->config, good[i]));
  const char *bad[] = { "", "+", "us+", "+dvorak", "dvorak", "au+dvorak", "us+bepo", "caps", "pc105", "us,au",
                        "us\"; reboot", "us+dvorak+x", "../us", "US", "!" };
  for (gsize i = 0; i < G_N_ELEMENTS (bad); i++)
    {
      g_test_message ("%s", bad[i]);
      g_assert_false (system_keyboard_valid (fixture->config, bad[i]));
    }
}

static void
test_set (Fixture *fixture, gconstpointer data)
{
  g_autoptr (GError) error = NULL;
  g_autofree char *path = fixture_path (fixture, KEYBOARD);
  g_autofree char *setupcon = fixture_path (fixture, "setupcon"), *asked = fixture_path (fixture, "asked");
  write_file (path, START);
  g_autofree char *script = g_strdup_printf ("#!/bin/sh\necho \"$*\" >> '%s'\n", asked);
  write_file (setupcon, script);
  g_assert_cmpint (chmod (setupcon, 0755), ==, 0);
  g_free (fixture->config->setupcon);
  fixture->config->setupcon = g_strdup (setupcon);

  g_assert_true (system_keyboard_set (fixture->config, "us+dvorak", &error));
  g_assert_no_error (error);
  assert_layout (fixture, "us+dvorak");
  g_autofree char *said = read_file (asked);
  g_assert_cmpstr (said, ==, "--save-only -k\n");
  struct stat info;
  g_assert_cmpint (stat (path, &info), ==, 0);
  g_assert_cmpint (info.st_mode & 0777, ==, 0644);

  /* A computer whose console has no setupcon, or one that fails, still has
   * the layout at the login screen. */
  write_file (setupcon, "#!/bin/sh\nexit 3\n");
  g_assert_cmpint (chmod (setupcon, 0755), ==, 0);
  g_test_expect_message (G_LOG_DOMAIN, G_LOG_LEVEL_MESSAGE, "*setupcon ended with 3*");
  g_assert_true (system_keyboard_set (fixture->config, "au", &error));
  g_test_assert_expected_messages ();
  assert_layout (fixture, "au");
  g_assert_cmpint (g_unlink (setupcon), ==, 0);
  g_test_expect_message (G_LOG_DOMAIN, G_LOG_LEVEL_MESSAGE, "*is not installed*");
  g_assert_true (system_keyboard_set (fixture->config, "gb", &error));
  g_test_assert_expected_messages ();
  assert_layout (fixture, "gb");
}

int
main (int argc, char *argv[])
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/keyboard/read", Fixture, NULL, fixture_set_up, test_read, fixture_tear_down);
  g_test_add ("/keyboard/text", Fixture, NULL, fixture_set_up, test_text, fixture_tear_down);
  g_test_add ("/keyboard/valid", Fixture, NULL, fixture_set_up, test_valid, fixture_tear_down);
  g_test_add ("/keyboard/set", Fixture, NULL, fixture_set_up, test_set, fixture_tear_down);
  return g_test_run ();
}
