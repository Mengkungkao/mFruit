/* Who is a person, who administers, and which names and passwords will do.
 * Adding, changing and deleting are tested on a bus, with a stand-in for
 * AccountsService, by tests/test_system.py. */

#include "helpers.h"
#include "people.h"

static void
test_reading (Fixture *fixture, gconstpointer data)
{
  g_autofree char *group = g_build_filename (fixture->root, "etc/group", NULL);
  write_file (group, "root:x:0:\nsudo:x:27:guest,bob.b-2\n");
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) people = system_people_read (fixture->config, &error);
  g_assert_no_error (error);
  /* Not the system's own, nor who cannot log in. */
  g_assert_cmpuint (people->len, ==, 2);
  const SystemPerson *ann = people->pdata[0];
  const SystemPerson *bob = people->pdata[1];
  g_assert_cmpuint (ann->uid, ==, 1000);
  g_assert_cmpstr (ann->name, ==, "ann");
  g_assert_cmpstr (ann->real_name, ==, "Ann");
  g_assert_cmpstr (ann->home, ==, "/home/ann");
  g_assert_false (ann->administrator);
  g_assert_cmpstr (bob->real_name, ==, "");
  g_assert_true (bob->administrator);

  /* Without the groups nobody can tell who administers. */
  g_unlink (group);
  g_assert_null (system_people_read (fixture->config, &error));
  g_assert_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED);
}

static void
test_names_and_passwords (void)
{
  const char *const logins[] = { "a", "ann", "ann-b_2", "abcdefghijklmnopqrstuvwxyz012345" };
  for (gsize i = 0; i < G_N_ELEMENTS (logins); i++)
    g_assert_true (system_people_login_valid (logins[i]));
  const char *const wrong[] = { "", "-a", "_a", "2a", "Ann", "a.b", "a b", "a/b", "a:b", "\u00e4",
                                "abcdefghijklmnopqrstuvwxyz0123456" };
  for (gsize i = 0; i < G_N_ELEMENTS (wrong); i++)
    g_assert_false (system_people_login_valid (wrong[i]));

  g_assert_true (system_people_name_valid ("Zo\u00eb O'Brien-Smith"));
  const char *const names[] = { "", "  ", "a,b", "a:b", "a\nb", "a\x7f" };
  for (gsize i = 0; i < G_N_ELEMENTS (names); i++)
    g_assert_false (system_people_name_valid (names[i]));

  g_assert_true (system_people_password_valid ("\u00e4bcdef"));
  const char *const passwords[] = { "", "\u00e4bcde", "abc\ndef" };
  for (gsize i = 0; i < G_N_ELEMENTS (passwords); i++)
    g_assert_false (system_people_password_valid (passwords[i]));
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  ADD ("/people/reading", test_reading);
  g_test_add_func ("/people/names-and-passwords", test_names_and_passwords);
  return g_test_run ();
}
