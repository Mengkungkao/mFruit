/* A person's passcode: set, checked, and given up after too many tries; and
 * how the tries of a password are counted. */

#include "passcode.h"
#include "helpers.h"

/* "right", as openssl passwd -6 -salt salt has it. */
#define HASH_OF_RIGHT \
  "$6$salt$vBy9sDCxqmqmfqBK5nmzr1kUIMkq7zYdlIyWD/n41gv0wdATFYfB4I23B0JdtdxxxIQE3SB7pygxUpkBZeF7a/"

typedef struct {
  char *dir;
  char *folder;
  char *memory;
  SystemTries tries;
} Place;

static void
set_up (Place *place, gconstpointer data)
{
  place->dir = g_dir_make_tmp ("mfruitos-passcode-XXXXXX", NULL);
  place->folder = g_build_filename (place->dir, "passcode", NULL);
  place->memory = g_build_filename (place->dir, "memory", NULL);
  place->tries = (SystemTries) { place->folder, place->memory, "this-start", 1000 };
}

static void
tear_down (Place *place, gconstpointer data)
{
  remove_tree (place->dir);
  g_free (place->dir);
  g_free (place->folder);
  g_free (place->memory);
}

static SystemPasscodeAnswer
ask (Place *place, const char *code)
{
  SystemPasscodeAnswer answer;
  g_autoptr (GError) error = NULL;
  g_assert_true (system_passcode_check (&place->tries, "ann", 1000, code, &answer, &error));
  g_assert_no_error (error);
  return answer;
}

static void
set (Place *place, const char *code)
{
  g_autoptr (GError) error = NULL;
  system_passcode_set (&place->tries, "ann", 1000, code, &error);
  g_assert_no_error (error);
}

static void
test_six_digits (void)
{
  g_assert_true (system_passcode_valid ("000000"));
  g_assert_true (system_passcode_valid ("193847"));
  const char *wrong[] = { "", "12345", "1234567", "12345a", " 12345", "12345\n", "-12345", "\xd9\xa1\xd9\xa2\xd9\xa3" };
  for (gsize i = 0; i < G_N_ELEMENTS (wrong); i++)
    g_assert_false (system_passcode_valid (wrong[i]));
}

static void
test_right_and_wrong (Place *place, gconstpointer data)
{
  /* Without one, or a folder. */
  g_assert_false (system_passcode_usable (place->folder, "ann", 1000));
  g_assert_cmpint (ask (place, "193847"), ==, SYSTEM_PASSCODE_NEEDS_PASSWORD);
  g_assert_false (g_file_test (place->folder, G_FILE_TEST_EXISTS));

  set (place, "193847");
  g_assert_true (system_passcode_usable (place->folder, "ann", 1000));
  g_assert_cmpint (ask (place, "193847"), ==, SYSTEM_PASSCODE_RIGHT);
  g_assert_cmpint (ask (place, "193848"), ==, SYSTEM_PASSCODE_WRONG);
  /* Another one takes its place. */
  set (place, "000000");
  g_assert_cmpint (ask (place, "193847"), ==, SYSTEM_PASSCODE_WRONG);
  g_assert_cmpint (ask (place, "000000"), ==, SYSTEM_PASSCODE_RIGHT);
  /* Somebody else, who got the number. */
  g_assert_false (system_passcode_usable (place->folder, "bob", 1000));

  g_assert_true (system_passcode_remove (&place->tries, 1000, NULL));
  g_assert_false (system_passcode_usable (place->folder, "ann", 1000));
  g_assert_true (system_passcode_remove (&place->tries, 1000, NULL));
}

static void
test_kept_where_only_root_reads (Place *place, gconstpointer data)
{
  set (place, "193847");
  g_autofree char *path = g_build_filename (place->folder, "1000", NULL);
  g_autofree char *text = read_file (path);
  g_assert_true (g_str_has_prefix (text, "ann:$y$"));
  g_assert_null (strstr (text, "193847"));
  GStatBuf info;
  g_assert_cmpint (g_stat (path, &info), ==, 0);
  g_assert_cmpint (info.st_mode & 0777, ==, 0600);
  /* The login screen sees that there is one. */
  g_assert_cmpint (g_stat (place->folder, &info), ==, 0);
  g_assert_cmpint (info.st_mode & 0777, ==, 0755);
}

/* So many wrong ones in a row, each another one, and each after its wait. */
static void
wrong_ones (Place *place, guint count)
{
  for (guint i = 0; i < count; i++)
    {
      g_autofree char *code = g_strdup_printf ("%06u", 500000 + i);
      place->tries.now += system_tries_left (&place->tries, 1000, SYSTEM_TRIES_PASSCODE);
      g_assert_cmpint (ask (place, code), ==, SYSTEM_PASSCODE_WRONG);
    }
}

static void
test_too_many_tries (Place *place, gconstpointer data)
{
  set (place, "193847");
  wrong_ones (place, SYSTEM_PASSCODE_TRIES - 1);
  /* What is no passcode is no try. */
  g_assert_cmpint (ask (place, "secret"), ==, SYSTEM_PASSCODE_WRONG);
  g_assert_true (system_passcode_usable (place->folder, "ann", 1000));
  /* A right one starts again. */
  place->tries.now += 2 * 60 * 60;
  g_assert_cmpint (ask (place, "193847"), ==, SYSTEM_PASSCODE_RIGHT);
  wrong_ones (place, SYSTEM_PASSCODE_TRIES - 1);
  place->tries.now += 2 * 60 * 60;
  g_assert_cmpint (ask (place, "111111"), ==, SYSTEM_PASSCODE_NEEDS_PASSWORD);
  g_assert_false (system_passcode_usable (place->folder, "ann", 1000));
  /* There is nothing to wait for. */
  g_assert_cmpint (system_tries_left (&place->tries, 1000, SYSTEM_TRIES_PASSCODE), ==, 0);
  g_assert_cmpint (ask (place, "193847"), ==, SYSTEM_PASSCODE_NEEDS_PASSWORD);

  g_assert_true (system_password_was_right (&place->tries, 1000, NULL));
  g_assert_cmpint (ask (place, "193847"), ==, SYSTEM_PASSCODE_RIGHT);
}

static void
test_waits (Place *place, gconstpointer data)
{
  set (place, "193847");
  wrong_ones (place, 3);
  g_assert_cmpint (system_tries_left (&place->tries, 1000, SYSTEM_TRIES_PASSCODE), ==, 0);
  g_assert_cmpint (ask (place, "400000"), ==, SYSTEM_PASSCODE_WRONG);
  g_assert_cmpint (system_tries_left (&place->tries, 1000, SYSTEM_TRIES_PASSCODE), ==, 60);
  /* Neither checked nor counted, not even the right one. */
  for (int i = 0; i < 20; i++)
    g_assert_cmpint (ask (place, "193847"), ==, SYSTEM_PASSCODE_WAITS);
  place->tries.now += 59;
  g_assert_cmpint (ask (place, "193847"), ==, SYSTEM_PASSCODE_WAITS);
  place->tries.now += 1;
  g_assert_cmpint (ask (place, "400001"), ==, SYSTEM_PASSCODE_WRONG);
  g_assert_cmpint (system_tries_left (&place->tries, 1000, SYSTEM_TRIES_PASSCODE), ==, 300);
  place->tries.now += 300;
  g_assert_cmpint (ask (place, "193847"), ==, SYSTEM_PASSCODE_RIGHT);
  wrong_ones (place, 3);
  g_assert_cmpint (system_tries_left (&place->tries, 1000, SYSTEM_TRIES_PASSCODE), ==, 0);
}

static void
test_the_same_wrong_one (Place *place, gconstpointer data)
{
  set (place, "193847");
  for (int i = 0; i < 20; i++)
    g_assert_cmpint (ask (place, "111111"), ==, SYSTEM_PASSCODE_WRONG);
  g_assert_cmpuint (system_tries_count (&place->tries, 1000, SYSTEM_TRIES_PASSCODE, 99), ==, 1);
  g_assert_cmpint (ask (place, "222222"), ==, SYSTEM_PASSCODE_WRONG);
  g_assert_cmpint (ask (place, "111111"), ==, SYSTEM_PASSCODE_WRONG);
  g_assert_cmpuint (system_tries_count (&place->tries, 1000, SYSTEM_TRIES_PASSCODE, 99), ==, 3);
  /* It becomes the right one. */
  set (place, "111111");
  g_assert_cmpint (ask (place, "111111"), ==, SYSTEM_PASSCODE_RIGHT);
}

static gboolean
may (Place *place, const char *password)
{
  gboolean answer;
  g_autoptr (GError) error = NULL;
  g_assert_true (system_password_try (&place->tries, 1000, password, &answer, &error));
  g_assert_no_error (error);
  return answer;
}

static guint
passwords (Place *place)
{
  return system_tries_count (&place->tries, 1000, SYSTEM_TRIES_PASSWORD, 99);
}

static void
test_passwords_are_counted (Place *place, gconstpointer data)
{
  /* Without a passcode, and without a folder. */
  const char *words[] = { "a", "b", "c", "d" };
  for (guint i = 0; i < G_N_ELEMENTS (words); i++)
    g_assert_true (may (place, words[i]));
  g_assert_cmpuint (passwords (place), ==, 4);
  for (int i = 0; i < 20; i++)
    g_assert_false (may (place, "e"));
  place->tries.now += 60;
  /* The last one again, and nothing at all. */
  g_assert_true (may (place, "d"));
  g_assert_true (may (place, ""));
  g_assert_cmpuint (passwords (place), ==, 4);
  g_assert_true (may (place, "e"));
  g_assert_cmpint (system_tries_left (&place->tries, 1000, SYSTEM_TRIES_PASSWORD), ==, 300);

  /* From the eighth on, two hours each. */
  for (guint i = 6; i <= 12; i++)
    {
      place->tries.now += system_tries_left (&place->tries, 1000, SYSTEM_TRIES_PASSWORD);
      g_autofree char *word = g_strdup_printf ("word %u", i);
      g_assert_true (may (place, word));
      g_assert_cmpuint (passwords (place), ==, i);
    }
  g_assert_cmpint (system_tries_left (&place->tries, 1000, SYSTEM_TRIES_PASSWORD), ==, 2 * 60 * 60);
  g_assert_true (system_password_was_right (&place->tries, 1000, NULL));
  g_assert_cmpuint (passwords (place), ==, 0);
  g_assert_true (may (place, "word 12"));
}

static void
test_a_wrong_passcode_is_no_password (Place *place, gconstpointer data)
{
  set (place, "193847");
  for (guint i = 1; i <= SYSTEM_PASSCODE_TRIES; i++)
    {
      /* As PAM does at the login screen. */
      g_autofree char *code = g_strdup_printf ("%06u", i);
      place->tries.now += system_tries_left (&place->tries, 1000, SYSTEM_TRIES_PASSCODE);
      g_assert_cmpint (ask (place, code), ==,
                       i < SYSTEM_PASSCODE_TRIES ? SYSTEM_PASSCODE_WRONG : SYSTEM_PASSCODE_NEEDS_PASSWORD);
      g_assert_true (may (place, code));
      g_assert_cmpuint (passwords (place), ==, 0);
    }
  /* Now six digits are a password. */
  g_assert_true (may (place, "777777"));
  g_assert_cmpuint (passwords (place), ==, 1);
  /* The passcode's wait is not the password's, and a right passcode
   * forgets both. */
  set (place, "193847");
  wrong_ones (place, 5);
  g_assert_true (may (place, "a"));
  place->tries.now += 300;
  g_assert_cmpint (ask (place, "193847"), ==, SYSTEM_PASSCODE_RIGHT);
  g_assert_cmpuint (passwords (place), ==, 0);
}

static void
test_passwords_that_cannot_be_counted (Place *place, gconstpointer data)
{
  /* Nobody is shut out of their computer for a full card. */
  g_assert_cmpint (g_mkdir (place->folder, 0755), ==, 0);
  g_autofree char *tries = g_build_filename (place->folder, "1000.password-tries", NULL);
  write_file (tries, "many\n");
  g_assert_true (may (place, "a"));
  g_assert_cmpuint (passwords (place), ==, 1);
  g_unlink (tries);
  g_autofree char *inside = g_build_filename (tries, "file", NULL);
  write_file (inside, "");
  gboolean answer = FALSE;
  g_autoptr (GError) error = NULL;
  g_assert_false (system_password_try (&place->tries, 1000, "b", &answer, &error));
  g_assert_nonnull (error);
  g_assert_true (answer);
}

static void
test_a_count_that_cannot_be_kept (Place *place, gconstpointer data)
{
  /* Without the count there would be no end of tries. */
  set (place, "193847");
  g_autofree char *tries = g_build_filename (place->folder, "1000.tries", NULL);
  write_file (tries, "many\n");
  g_assert_cmpint (ask (place, "193847"), ==, SYSTEM_PASSCODE_NEEDS_PASSWORD);
  g_assert_false (system_passcode_usable (place->folder, "ann", 1000));
  g_assert_true (system_password_was_right (&place->tries, 1000, NULL));
  g_unlink (tries);
  g_assert_cmpint (g_mkdir (tries, 0755), ==, 0);
  g_autofree char *inside = g_build_filename (tries, "file", NULL);
  write_file (inside, "");
  SystemPasscodeAnswer answer;
  g_autoptr (GError) error = NULL;
  g_assert_false (system_passcode_check (&place->tries, "ann", 1000, "193847", &answer, &error));
  g_assert_nonnull (error);
  g_assert_cmpint (answer, ==, SYSTEM_PASSCODE_NEEDS_PASSWORD);
}

static void
test_the_password (Place *place, gconstpointer data)
{
  g_autofree char *shadow = g_build_filename (place->dir, "shadow", NULL);
  write_file (shadow, "root:*:20000:0:99999:7:::\n"
                      "ann:" HASH_OF_RIGHT ":20000:0:99999:7:::\n"
                      "open::20000:0:99999:7:::\n"
                      "shut:!" HASH_OF_RIGHT ":20000:0:99999:7:::\n");
  g_assert_true (system_password_right (shadow, "ann", "right"));
  g_assert_false (system_password_right (shadow, "ann", "wrong"));
  g_assert_false (system_password_right (shadow, "ann", ""));
  g_assert_false (system_password_right (shadow, "open", ""));
  g_assert_false (system_password_right (shadow, "shut", "right"));
  g_assert_false (system_password_right (shadow, "root", "*"));
  g_assert_false (system_password_right (shadow, "nobody", "right"));
  g_assert_false (system_password_right ("/nonexistent", "ann", "right"));
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/passcode/six-digits", test_six_digits);
#define ADD_PLACE(path, test) g_test_add (path, Place, NULL, set_up, test, tear_down)
  ADD_PLACE ("/passcode/right-and-wrong", test_right_and_wrong);
  ADD_PLACE ("/passcode/kept-where-only-root-reads", test_kept_where_only_root_reads);
  ADD_PLACE ("/passcode/too-many-tries", test_too_many_tries);
  ADD_PLACE ("/passcode/waits", test_waits);
  ADD_PLACE ("/passcode/the-same-wrong-one", test_the_same_wrong_one);
  ADD_PLACE ("/passcode/passwords-are-counted", test_passwords_are_counted);
  ADD_PLACE ("/passcode/a-wrong-passcode-is-no-password", test_a_wrong_passcode_is_no_password);
  ADD_PLACE ("/passcode/passwords-that-cannot-be-counted", test_passwords_that_cannot_be_counted);
  ADD_PLACE ("/passcode/a-count-that-cannot-be-kept", test_a_count_that_cannot_be_kept);
  ADD_PLACE ("/passcode/the-password", test_the_password);
  return g_test_run ();
}
