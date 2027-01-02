/* Wrong tries in a row: how long they wait, across turning the computer off,
 * and that the same one twice counts once. */

#include "tries.h"
#include "helpers.h"

#include <sys/stat.h>

typedef struct {
  char *dir;
  char *folder;
  char *memory;
  SystemTries tries;
} Place;

static void
set_up (Place *place, gconstpointer data)
{
  place->dir = g_dir_make_tmp ("mfruitos-tries-XXXXXX", NULL);
  place->folder = g_build_filename (place->dir, "kept", NULL);
  place->memory = g_build_filename (place->dir, "memory", NULL);
  g_assert_cmpint (g_mkdir (place->folder, 0755), ==, 0);
  place->tries = (SystemTries) { place->folder, place->memory, "first-start", 1000 };
}

static void
tear_down (Place *place, gconstpointer data)
{
  remove_tree (place->dir);
  g_free (place->dir);
  g_free (place->folder);
  g_free (place->memory);
}

static void
turn_off_and_on (Place *place, gint64 now)
{
  g_strlcpy (place->tries.start, "second-start", sizeof place->tries.start);
  place->tries.now = now;
}

static void
keep (Place *place, SystemTriesKind kind, guint count)
{
  g_autoptr (GError) error = NULL;
  g_assert_true (system_tries_keep (&place->tries, 1000, kind, count, TRUE, &error));
  g_assert_no_error (error);
}

static gint64
left (Place *place, SystemTriesKind kind)
{
  return system_tries_left (&place->tries, 1000, kind);
}

static gboolean
there (Place *place, const char *name)
{
  g_autofree char *path = g_build_filename (place->folder, name, NULL);
  return g_file_test (path, G_FILE_TEST_EXISTS);
}

static void
test_how_long (void)
{
  const guint minutes[] = { 0, 0, 0, 0, 1, 5, 10, 60, 120, 120, 120, 120 };
  for (guint count = 0; count < G_N_ELEMENTS (minutes); count++)
    g_assert_cmpuint (system_tries_wait (count), ==, minutes[count] * 60);
  g_assert_cmpuint (system_tries_wait (G_MAXINT), ==, 2 * 60 * 60);
}

static void
test_this_moment (void)
{
  SystemTries tries;
  system_tries_init (&tries, "/kept", "/memory");
  g_assert_cmpuint (strlen (tries.start), ==, 36);
  g_assert_cmpint (tries.now, >, 0);
  g_assert_cmpstr (tries.folder, ==, "/kept");
  g_assert_cmpstr (tries.memory, ==, "/memory");
}

static void
test_waits (Place *place, gconstpointer data)
{
  g_assert_cmpint (left (place, SYSTEM_TRIES_PASSCODE), ==, 0);
  keep (place, SYSTEM_TRIES_PASSCODE, 3);
  g_assert_cmpint (left (place, SYSTEM_TRIES_PASSCODE), ==, 0);
  g_assert_false (there (place, "1000.wait"));
  keep (place, SYSTEM_TRIES_PASSCODE, 6);
  g_assert_cmpuint (system_tries_count (&place->tries, 1000, SYSTEM_TRIES_PASSCODE, 99), ==, 6);
  g_assert_cmpint (left (place, SYSTEM_TRIES_PASSCODE), ==, 600);
  /* The password's own, and somebody else's. */
  g_assert_cmpint (left (place, SYSTEM_TRIES_PASSWORD), ==, 0);
  g_assert_cmpint (system_tries_left (&place->tries, 1001, SYSTEM_TRIES_PASSCODE), ==, 0);
  place->tries.now += 599;
  g_assert_cmpint (left (place, SYSTEM_TRIES_PASSCODE), ==, 1);
  place->tries.now += 1;
  g_assert_cmpint (left (place, SYSTEM_TRIES_PASSCODE), ==, 0);
  /* Long after. */
  place->tries.now += 100000;
  g_assert_cmpint (left (place, SYSTEM_TRIES_PASSCODE), ==, 0);
}

static void
test_who_reads_what (Place *place, gconstpointer data)
{
  keep (place, SYSTEM_TRIES_PASSWORD, 5);
  GStatBuf info;
  g_autofree char *count = g_build_filename (place->folder, "1000.password-tries", NULL);
  g_assert_cmpint (g_stat (count, &info), ==, 0);
  g_assert_cmpint (info.st_mode & 0777, ==, 0600);
  /* The login screen shows how long. */
  g_autofree char *waiting = g_build_filename (place->folder, "1000.password-wait", NULL);
  g_assert_cmpint (g_stat (waiting, &info), ==, 0);
  g_assert_cmpint (info.st_mode & 0777, ==, 0644);
  g_autofree char *text = read_file (waiting);
  g_assert_cmpstr (text, ==, "first-start 1300 300\n");
}

static void
test_turned_off_meanwhile (Place *place, gconstpointer data)
{
  keep (place, SYSTEM_TRIES_PASSWORD, 7);
  place->tries.now += 3000;
  g_assert_cmpint (left (place, SYSTEM_TRIES_PASSWORD), ==, 600);
  /* All of it again, from the start on, whatever the numbers in the file. */
  turn_off_and_on (place, 20);
  g_assert_cmpint (left (place, SYSTEM_TRIES_PASSWORD), ==, 3580);
  place->tries.now = 3600;
  g_assert_cmpint (left (place, SYSTEM_TRIES_PASSWORD), ==, 0);
}

static void
test_what_is_over_goes (Place *place, gconstpointer data)
{
  g_assert_cmpint (system_tries_serve (&place->tries), ==, -1);
  keep (place, SYSTEM_TRIES_PASSCODE, 4);
  keep (place, SYSTEM_TRIES_PASSWORD, 5);
  g_assert_cmpint (system_tries_serve (&place->tries), ==, 60);
  place->tries.now += 60;
  g_assert_cmpint (system_tries_serve (&place->tries), ==, 240);
  g_assert_false (there (place, "1000.wait"));
  g_assert_true (there (place, "1000.password-wait"));
  /* How many there were stays. */
  g_assert_true (there (place, "1000.tries"));

  turn_off_and_on (place, 30);
  g_assert_cmpint (left (place, SYSTEM_TRIES_PASSCODE), ==, 0);
  g_assert_cmpint (system_tries_serve (&place->tries), ==, 270);
  g_autofree char *path = g_build_filename (place->folder, "1000.password-wait", NULL);
  g_autofree char *text = read_file (path);
  g_assert_cmpstr (text, ==, "second-start 300 300\n");
  place->tries.now = 300;
  g_assert_cmpint (system_tries_serve (&place->tries), ==, -1);
  g_assert_false (there (place, "1000.password-wait"));
}

static void
test_the_same_one (Place *place, gconstpointer data)
{
  const SystemTries *tries = &place->tries;
  g_assert_false (system_tries_same (tries, 1000, SYSTEM_TRIES_PASSWORD, "apple"));
  system_tries_remember (tries, 1000, SYSTEM_TRIES_PASSWORD, "apple");
  g_assert_true (system_tries_same (tries, 1000, SYSTEM_TRIES_PASSWORD, "apple"));
  g_assert_false (system_tries_same (tries, 1000, SYSTEM_TRIES_PASSWORD, "apples"));
  g_assert_false (system_tries_same (tries, 1000, SYSTEM_TRIES_PASSCODE, "apple"));
  g_assert_false (system_tries_same (tries, 1001, SYSTEM_TRIES_PASSWORD, "apple"));
  system_tries_remember (tries, 1000, SYSTEM_TRIES_PASSWORD, "pear");
  g_assert_false (system_tries_same (tries, 1000, SYSTEM_TRIES_PASSWORD, "apple"));

  /* In memory, for root only, and not as it was typed. */
  GStatBuf info;
  g_assert_cmpint (g_stat (place->memory, &info), ==, 0);
  g_assert_cmpint (info.st_mode & 0777, ==, 0700);
  const char *files[] = { "key", "1000.password" };
  for (guint i = 0; i < G_N_ELEMENTS (files); i++)
    {
      g_autofree char *path = g_build_filename (place->memory, files[i], NULL);
      g_assert_cmpint (g_stat (path, &info), ==, 0);
      g_assert_cmpint (info.st_mode & 0777, ==, 0600);
    }
  g_autofree char *path = g_build_filename (place->memory, "1000.password", NULL);
  g_autofree char *text = read_file (path);
  g_assert_cmpuint (strlen (text), ==, 64);
  g_assert_false (there (place, "1000.password"));
  /* Another key after the next start, another mark. */
  g_autofree char *key = g_build_filename (place->memory, "key", NULL);
  g_unlink (key);
  g_assert_false (system_tries_same (tries, 1000, SYSTEM_TRIES_PASSWORD, "pear"));
}

static void
test_forgotten (Place *place, gconstpointer data)
{
  keep (place, SYSTEM_TRIES_PASSCODE, 8);
  keep (place, SYSTEM_TRIES_PASSWORD, 9);
  system_tries_remember (&place->tries, 1000, SYSTEM_TRIES_PASSWORD, "apple");
  g_assert_true (system_tries_forget (&place->tries, 1000, NULL));
  const char *files[] = { "1000.tries", "1000.wait", "1000.password-tries", "1000.password-wait" };
  for (guint i = 0; i < G_N_ELEMENTS (files); i++)
    g_assert_false (there (place, files[i]));
  g_assert_false (system_tries_same (&place->tries, 1000, SYSTEM_TRIES_PASSWORD, "apple"));
  g_assert_true (system_tries_forget (&place->tries, 1000, NULL));
}

static void
test_files_that_say_nothing (Place *place, gconstpointer data)
{
  g_autofree char *count = g_build_filename (place->folder, "1000.tries", NULL);
  g_autofree char *waiting = g_build_filename (place->folder, "1000.wait", NULL);
  const char *texts[] = { "", "many\n", "-3\n", "first-start", "first-start 5000 -1\n", "first-start 5000 x\n" };
  for (guint i = 0; i < G_N_ELEMENTS (texts); i++)
    {
      write_file (count, texts[i]);
      write_file (waiting, texts[i]);
      g_assert_cmpuint (system_tries_count (&place->tries, 1000, SYSTEM_TRIES_PASSCODE, 7), ==, 7);
      g_assert_cmpint (left (place, SYSTEM_TRIES_PASSCODE), ==, 0);
    }
  /* Never longer than it takes. */
  write_file (waiting, "first-start 999999999 60\n");
  g_assert_cmpint (left (place, SYSTEM_TRIES_PASSCODE), ==, 60);
  write_file (waiting, "nonsense\n");
  g_assert_cmpint (system_tries_serve (&place->tries), ==, -1);
  g_assert_false (there (place, "1000.wait"));
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/tries/how-long", test_how_long);
  g_test_add_func ("/tries/this-moment", test_this_moment);
#define ADD_PLACE(path, test) g_test_add (path, Place, NULL, set_up, test, tear_down)
  ADD_PLACE ("/tries/waits", test_waits);
  ADD_PLACE ("/tries/who-reads-what", test_who_reads_what);
  ADD_PLACE ("/tries/turned-off-meanwhile", test_turned_off_meanwhile);
  ADD_PLACE ("/tries/what-is-over-goes", test_what_is_over_goes);
  ADD_PLACE ("/tries/the-same-one", test_the_same_one);
  ADD_PLACE ("/tries/forgotten", test_forgotten);
  ADD_PLACE ("/tries/files-that-say-nothing", test_files_that_say_nothing);
  return g_test_run ();
}
