/* The key of the saved passwords: opened with the password and with the
 * passcode, and with nothing else. */

#include "keys.h"
#include "helpers.h"

typedef struct {
  char *dir;
  char *folder;
  char *memory;
  SystemTries tries;
} Place;

static void
set_up (Place *place, gconstpointer data)
{
  place->dir = g_dir_make_tmp ("mfruitos-keys-XXXXXX", NULL);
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

static void
seal (Place *place, SystemTriesKind kind, const char *secret, const char *key)
{
  g_autoptr (GError) error = NULL;
  system_keys_seal (&place->tries, "ann", 1000, kind, secret, key, &error);
  g_assert_no_error (error);
}

static void
assert_opens (Place *place, SystemTriesKind kind, const char *secret, const char *key)
{
  system_autokey char *opened = system_keys_open (&place->tries, "ann", 1000, kind, secret);
  g_assert_cmpstr (opened, ==, key);
}

static char *
sealed_file (Place *place)
{
  char *text = NULL;
  g_autofree char *path = system_tries_file (place->folder, 1000, ".keyring");
  g_file_get_contents (path, &text, NULL, NULL);
  return text;
}

static void
test_both_open_it (Place *place, gconstpointer data)
{
  system_autokey char *key = system_keys_new ();
  system_autokey char *other = system_keys_new ();
  g_assert_cmpuint (strlen (key), ==, 64);
  g_assert_cmpstr (key, !=, other);

  g_assert_false (system_keys_kept (&place->tries, "ann", 1000));
  seal (place, SYSTEM_TRIES_PASSWORD, "correct horse", key);
  assert_opens (place, SYSTEM_TRIES_PASSCODE, "123456", NULL);
  seal (place, SYSTEM_TRIES_PASSCODE, "123456", key);
  g_assert_true (system_keys_kept (&place->tries, "ann", 1000));
  assert_opens (place, SYSTEM_TRIES_PASSWORD, "correct horse", key);
  assert_opens (place, SYSTEM_TRIES_PASSCODE, "123456", key);
  /* Nothing else, and neither in the place of the other. */
  assert_opens (place, SYSTEM_TRIES_PASSWORD, "correct horsf", NULL);
  assert_opens (place, SYSTEM_TRIES_PASSWORD, "", NULL);
  assert_opens (place, SYSTEM_TRIES_PASSCODE, "123457", NULL);
  assert_opens (place, SYSTEM_TRIES_PASSWORD, "123456", NULL);

  /* Root's only, and nothing of them in it. */
  g_autofree char *path = system_tries_file (place->folder, 1000, ".keyring");
  GStatBuf info;
  g_assert_cmpint (g_stat (path, &info), ==, 0);
  g_assert_cmpuint (info.st_mode & 0777, ==, 0600);
  g_autofree char *text = sealed_file (place);
  g_assert_null (strstr (text, key));
  g_assert_null (strstr (text, "horse"));
  g_assert_null (strstr (text, "123456"));

  /* Another passcode takes the place of the first. */
  seal (place, SYSTEM_TRIES_PASSCODE, "654321", key);
  assert_opens (place, SYSTEM_TRIES_PASSCODE, "123456", NULL);
  assert_opens (place, SYSTEM_TRIES_PASSCODE, "654321", key);
  assert_opens (place, SYSTEM_TRIES_PASSWORD, "correct horse", key);

  g_assert_true (system_keys_unseal (&place->tries, "ann", 1000, SYSTEM_TRIES_PASSCODE, NULL));
  assert_opens (place, SYSTEM_TRIES_PASSCODE, "654321", NULL);
  assert_opens (place, SYSTEM_TRIES_PASSWORD, "correct horse", key);
  g_assert_true (system_keys_delete (&place->tries, 1000, NULL));
  g_assert_false (system_keys_kept (&place->tries, "ann", 1000));
}

static void
test_never_the_same_twice (Place *place, gconstpointer data)
{
  system_autokey char *key = system_keys_new ();
  seal (place, SYSTEM_TRIES_PASSWORD, "horse", key);
  g_autofree char *first = sealed_file (place);
  seal (place, SYSTEM_TRIES_PASSWORD, "horse", key);
  g_autofree char *second = sealed_file (place);
  g_auto (GStrv) a = g_strsplit_set (first, ":\n", -1);
  g_auto (GStrv) b = g_strsplit_set (second, ":\n", -1);
  /* name, ann, password, salt, nonce, sealed */
  g_assert_cmpuint (g_strv_length (a), ==, 7);
  for (guint i = 3; i < 6; i++)
    g_assert_cmpstr (a[i], !=, b[i]);
}

static void
test_a_changed_file (Place *place, gconstpointer data)
{
  system_autokey char *key = system_keys_new ();
  seal (place, SYSTEM_TRIES_PASSWORD, "horse", key);
  g_autofree char *good = sealed_file (place);
  g_autofree char *path = system_tries_file (place->folder, 1000, ".keyring");
  /* Any letter of what is sealed, and a file that was cut off. */
  const gsize length = strlen (good);
  const gsize places[] = { length - 2, length - 40, length - 100, length - 175 };
  for (guint i = 0; i < G_N_ELEMENTS (places); i++)
    {
      g_autofree char *bad = g_strdup (good);
      bad[places[i]] = bad[places[i]] == '0' ? '1' : '0';
      write_file (path, bad);
      assert_opens (place, SYSTEM_TRIES_PASSWORD, "horse", NULL);
      bad[places[i]] = '\0';
      write_file (path, bad);
      assert_opens (place, SYSTEM_TRIES_PASSWORD, "horse", NULL);
    }
  write_file (path, good);
  assert_opens (place, SYSTEM_TRIES_PASSWORD, "horse", key);
  /* Somebody else has the number now. */
  g_assert_false (system_keys_kept (&place->tries, "bob", 1000));
  g_assert_null (system_keys_open (&place->tries, "bob", 1000, SYSTEM_TRIES_PASSWORD, "horse"));
  g_autofree char *renamed = g_strconcat ("name:bob", strchr (good, '\n'), NULL);
  write_file (path, renamed);
  g_assert_null (system_keys_open (&place->tries, "bob", 1000, SYSTEM_TRIES_PASSWORD, "horse"));
}

/* As version 0.20 wrote it. Files like this are on people's cards: who cannot
 * open them any more has lost the passwords they saved. */
static const char KEPT[] =
  "name:ann\n"
  "passcode:$y$jAT$Cf2uVVvRhLWBcNRfFqoKU.:c955fefd59eddc1aa3771fcc:d093cd0f1cf2b7fd37cffa3b7cd1697ecb5b"
  "459fdb9ab23addfa613383d26b1dce1bda5260ef2a2c0bfd000157ec3d85c62505d4c8241089b904c0f54627f096ebeb4a6359d8a03044d0b3ba2d8708f1\n"
  "password:$y$jAT$omSKJfbZ1IeUmRUXicSVD/:95c602e4563b91b6d37032e6:91082e7be3ffb1c85c5d606d231d18e0a071"
  "b7ce3832775ee2d04cd2dea4b9721c8750eefef46d78fcf9ab14d8bffb0a9147f7769ee4e8e7cb94dbc9f2d77e96a8e81212e1ccca99acb3fc0ce37abf41\n";

static void
test_a_file_from_before (Place *place, gconstpointer data)
{
  const char *key = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
  g_autofree char *path = system_tries_file (place->folder, 1000, ".keyring");
  g_assert_cmpint (g_mkdir_with_parents (place->folder, 0700), ==, 0);
  write_file (path, KEPT);
  assert_opens (place, SYSTEM_TRIES_PASSWORD, "correct horse", key);
  assert_opens (place, SYSTEM_TRIES_PASSCODE, "123456", key);
}

static void
test_what_is_seen_gets_it (Place *place, gconstpointer data)
{
  system_autokey char *key = system_keys_new ();
  /* Without a key nothing happens. */
  system_keys_seen (&place->tries, "ann", 1000, SYSTEM_TRIES_PASSWORD, "old");
  g_assert_null (system_keys_known (&place->tries, 1000));
  g_assert_false (system_keys_kept (&place->tries, "ann", 1000));

  seal (place, SYSTEM_TRIES_PASSWORD, "old", key);
  /* Nobody knows it: a new password cannot get it. */
  system_keys_seen (&place->tries, "ann", 1000, SYSTEM_TRIES_PASSWORD, "new");
  assert_opens (place, SYSTEM_TRIES_PASSWORD, "new", NULL);
  system_keys_seen (&place->tries, "ann", 1000, SYSTEM_TRIES_PASSWORD, "old");
  system_autokey char *known = system_keys_known (&place->tries, 1000);
  g_assert_cmpstr (known, ==, key);
  g_autofree char *path = system_tries_file (place->memory, 1000, ".key");
  GStatBuf info;
  g_assert_cmpint (g_stat (path, &info), ==, 0);
  g_assert_cmpuint (info.st_mode & 0777, ==, 0600);

  system_keys_seen (&place->tries, "ann", 1000, SYSTEM_TRIES_PASSWORD, "new");
  system_keys_seen (&place->tries, "ann", 1000, SYSTEM_TRIES_PASSCODE, "123456");
  assert_opens (place, SYSTEM_TRIES_PASSWORD, "new", key);
  assert_opens (place, SYSTEM_TRIES_PASSWORD, "old", NULL);
  assert_opens (place, SYSTEM_TRIES_PASSCODE, "123456", key);

  system_keys_forget (&place->tries, 1000);
  g_assert_null (system_keys_known (&place->tries, 1000));
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/keys/both-open-it", Place, NULL, set_up, test_both_open_it, tear_down);
  g_test_add ("/keys/never-the-same-twice", Place, NULL, set_up, test_never_the_same_twice, tear_down);
  g_test_add ("/keys/a-changed-file", Place, NULL, set_up, test_a_changed_file, tear_down);
  g_test_add ("/keys/a-file-from-before", Place, NULL, set_up, test_a_file_from_before, tear_down);
  g_test_add ("/keys/what-is-seen-gets-it", Place, NULL, set_up, test_what_is_seen_gets_it, tear_down);
  return g_test_run ();
}
