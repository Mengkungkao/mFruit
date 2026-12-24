/* The settings store. */

#include "settings.h"
#include "helpers.h"

#include <unistd.h>

typedef struct {
  char *root;
  char *path;  /* the person's file */
  GStrv dirs;
  CoreSettings *store;
  GPtrArray *changes;  /* each change: its values as GVariant text, '|', the removed keys joined by ',' */
} Store;

static void
record (GVariant *values, const char * const *removed, gpointer data)
{
  Store *s = data;
  g_autofree char *text = g_variant_print (values, FALSE);
  g_autofree char *gone = g_strjoinv (",", (char **) removed);
  g_ptr_array_add (s->changes, g_strdup_printf ("%s|%s", text, gone));
}

static void
store_set_up (Store *s, gconstpointer data)
{
  s->root = make_tmp ();
  g_autofree char *usr = g_build_filename (s->root, "usr", NULL);
  g_autofree char *etc = g_build_filename (s->root, "etc", NULL);
  g_autofree char *first = g_build_filename (usr, "10-mfruitos.conf", NULL);
  g_autofree char *second = g_build_filename (usr, "20-other.conf", NULL);
  g_autofree char *site = g_build_filename (etc, "site.conf", NULL);
  g_autofree char *ignored = g_build_filename (usr, "ignored.txt", NULL);
  write_file (first, "[appearance]\naccent='orange'\nreduce-motion=false\n[dock]\nsize=uint32 40\n");
  write_file (second, "[appearance]\naccent='green'\n");
  write_file (site, "[appearance]\nwallpaper='/srv/w.png'\n");
  write_file (ignored, "[x]\ny=1\n");
  s->path = g_build_filename (s->root, "config", "mfruitos", "settings.conf", NULL);
  s->dirs = g_strdupv ((char *[]) { usr, etc, NULL });
  s->changes = g_ptr_array_new_with_free_func (g_free);
  s->store = core_settings_new (s->path, (const char * const *) s->dirs, record, s);
}

static void
store_tear_down (Store *s, gconstpointer data)
{
  core_settings_free (s->store);
  remove_tree (s->root);
  g_free (s->root);
  g_free (s->path);
  g_strfreev (s->dirs);
  g_ptr_array_unref (s->changes);
}

static void
assert_changes (Store *s, const char * const *expected)
{
  g_ptr_array_add (s->changes, NULL);
  g_assert_cmpstrv ((char **) s->changes->pdata, expected);
  g_ptr_array_set_size (s->changes, s->changes->len - 1);
}

static char *
text_of (GVariant *value)
{
  g_autoptr (GVariant) owned = g_variant_ref_sink (value);
  return g_variant_print (owned, TRUE);
}

static char *
get_text (Store *s, const char *key)
{
  g_autoptr (GError) error = NULL;
  GVariant *value = core_settings_get (s->store, key, &error);
  g_assert_no_error (error);
  char *text = g_variant_print (value, TRUE);
  g_variant_unref (value);
  return text;
}

static void
assert_set (Store *s, const char *key, GVariant *value)
{
  g_autoptr (GError) error = NULL;
  g_assert_true (core_settings_set (s->store, key, value, &error));
  g_assert_no_error (error);
}

static void
assert_refused (Store *s, const char *key, GVariant *value, int code)
{
  g_autoptr (GError) error = NULL;
  g_assert_false (core_settings_set (s->store, key, value, &error));
  g_assert_error (error, CORE_SETTING_ERROR, code);
}

static void
test_keys (void)
{
  const char *good[] = { "appearance.accent", "a.b", "dock.magnify.scale", "x-1.y-2" };
  for (guint i = 0; i < G_N_ELEMENTS (good); i++)
    g_assert_true (core_settings_check_key (good[i], NULL));
  g_autofree char *bs = g_strnfill (300, 'b');
  g_autofree char *long_key = g_strdup_printf ("a.%s", bs);
  const char *bad[] = { "", "accent", "Appearance.accent", "a..b", ".a.b", "a.b.", "a.b c", "a.-b", "a.b=c",
                        "a.b\n", long_key };
  for (guint i = 0; i < G_N_ELEMENTS (bad); i++)
    {
      g_autoptr (GError) error = NULL;
      g_test_message ("%s", bad[i]);
      g_assert_false (core_settings_check_key (bad[i], &error));
      g_assert_error (error, CORE_SETTING_ERROR, CORE_SETTING_ERROR_INVALID);
    }
}

static void
test_files_from_the_environment (void)
{
  const char *env[] = { "HOME=/home/p", "XDG_CONFIG_HOME=rel", NULL };
  g_autofree char *user = core_settings_user_file (env);
  g_assert_cmpstr (user, ==, "/home/p/.config/mfruitos/settings.conf");
  const char *config[] = { "HOME=/home/p", "XDG_CONFIG_HOME=/cfg", "MFRUITOS_SETTINGS_DEFAULTS=/a::/b", NULL };
  g_autofree char *configured = core_settings_user_file (config);
  g_assert_cmpstr (configured, ==, "/cfg/mfruitos/settings.conf");
  g_auto (GStrv) dirs = core_settings_default_dirs (config);
  const char *expected[] = { "/a", "/b", NULL };
  g_assert_cmpstrv (dirs, expected);
  g_auto (GStrv) defaults = core_settings_default_dirs (env);
  const char *expected_defaults[] = { "/usr/share/mfruitos/settings.d", "/etc/mfruitos/settings.d", NULL };
  g_assert_cmpstrv (defaults, expected_defaults);
}

static void
test_defaults_and_values (Store *s, gconstpointer data)
{
  /* A later file and a later folder win. */
  g_autofree char *values = text_of (core_settings_values (s->store));
  g_assert_cmpstr (values, ==,
                   "{'appearance.accent': <'green'>, 'appearance.reduce-motion': <false>, "
                   "'appearance.wallpaper': <'/srv/w.png'>, 'dock.size': <uint32 40>}");
  g_autofree char *size = get_text (s, "dock.size");
  g_assert_cmpstr (size, ==, "uint32 40");
  g_autoptr (GError) error = NULL;
  g_assert_null (core_settings_get (s->store, "appearance.missing", &error));
  g_assert_error (error, CORE_SETTING_ERROR, CORE_SETTING_ERROR_NOT_SET);

  assert_set (s, "appearance.accent", g_variant_new_string ("blue"));
  assert_set (s, "dock.size", g_variant_new_uint32 (48));
  const char *recent[] = { "a.desktop", "b's.desktop", NULL };
  assert_set (s, "shell.recent", g_variant_new_strv (recent, -1));
  assert_set (s, "shell.layout", g_variant_new_parsed ("{'pages': <2>}"));
  assert_set (s, "appearance.accent", g_variant_new_string ("blue"));  /* the same: nothing happens */
  assert_changes (s, (const char *const[]) { "{'appearance.accent': <'blue'>}|", "{'dock.size': <uint32 48>}|",
                                             "{'shell.recent': <['a.desktop', \"b's.desktop\"]>}|",
                                             "{'shell.layout': <{'pages': <2>}>}|", NULL });
  /* Kept as GVariant text, with the types it needs. */
  g_autofree char *text = read_file (s->path);
  g_assert_nonnull (strstr (text, "[appearance]\naccent='blue'\n"));
  g_assert_nonnull (strstr (text, "size=uint32 48"));
  g_assert_nonnull (strstr (text, "recent=['a.desktop', \"b's.desktop\"]"));

  /* A default's type is kept. */
  assert_refused (s, "dock.size", g_variant_new_int32 (48), CORE_SETTING_ERROR_WRONG_TYPE);
  g_autofree char *big = g_strnfill (70000, 'x');
  assert_refused (s, "a.big", g_variant_new_string (big), CORE_SETTING_ERROR_INVALID);
  assert_refused (s, "a.fd", g_variant_new_handle (0), CORE_SETTING_ERROR_INVALID);

  /* Read back as the same types by a new store. */
  g_autoptr (CoreSettings) again = core_settings_new (s->path, (const char * const *) s->dirs, NULL, NULL);
  g_autoptr (GVariant) before = g_variant_ref_sink (core_settings_values (s->store));
  g_autoptr (GVariant) after = g_variant_ref_sink (core_settings_values (again));
  g_assert_true (g_variant_equal (before, after));

  g_ptr_array_set_size (s->changes, 0);
  g_assert_true (core_settings_reset (s->store, "appearance.accent", NULL));
  g_assert_true (core_settings_reset (s->store, "shell.recent", NULL));
  g_assert_true (core_settings_reset (s->store, "shell.layout", NULL));
  g_assert_true (core_settings_reset (s->store, "never.set", NULL));
  assert_changes (s, (const char *const[]) { "{'appearance.accent': <'green'>}|", "{}|shell.recent",
                                             "{}|shell.layout", NULL });
  g_autofree char *left = read_file (s->path);
  g_assert_null (strstr (left, "accent"));
  g_assert_null (strstr (left, "[shell]"));
  g_assert_nonnull (strstr (left, "size=uint32 48"));
}

static void
test_file_edited_by_hand (Store *s, gconstpointer data)
{
  assert_set (s, "appearance.accent", g_variant_new_string ("blue"));
  write_file (s->path, "# my settings\n[appearance]\naccent='red'\n[dock]\nsize=12\n[bad key]\nx=1\n"
                       "[shell]\nrecent=not gvariant text\nnew=true\n");
  g_ptr_array_set_size (s->changes, 0);
  /* The key that is no key, the value that is no value and the int32 for a
   * uint32 default are left out, with a warning. */
  g_test_expect_message ("mfruitos-core", G_LOG_LEVEL_WARNING, "*: bad key.x left out: *is not a settings key*");
  g_test_expect_message ("mfruitos-core", G_LOG_LEVEL_WARNING, "*: shell.recent left out: *");
  g_test_expect_message ("mfruitos-core", G_LOG_LEVEL_WARNING,
                         "*: dock.size left out: its type is i, the default's u");
  core_settings_reload (s->store);
  g_test_assert_expected_messages ();
  assert_changes (s, (const char *const[]) { "{'appearance.accent': <'red'>, 'shell.new': <true>}|", NULL });
  g_autofree char *size = get_text (s, "dock.size");
  g_assert_cmpstr (size, ==, "uint32 40");
  /* Comments stay when the service writes the file. */
  assert_set (s, "shell.new", g_variant_new_boolean (FALSE));
  g_autofree char *text = read_file (s->path);
  g_assert_true (g_str_has_prefix (text, "# my settings\n"));
}

static void
test_unwritable_file_changes_nothing (Store *s, gconstpointer data)
{
  assert_set (s, "appearance.accent", g_variant_new_string ("blue"));
  g_autofree char *folder = g_path_get_dirname (s->path);
  g_assert_cmpint (g_chmod (folder, 0500), ==, 0);
  if (access (folder, W_OK) == 0)
    {
      g_test_skip ("running as root: the folder stays writable");
      return;
    }
  assert_refused (s, "appearance.accent", g_variant_new_string ("pink"), CORE_SETTING_ERROR_FAILED);
  g_autofree char *accent = get_text (s, "appearance.accent");
  g_assert_cmpstr (accent, ==, "'blue'");
  g_assert_cmpuint (s->changes->len, ==, 1);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/settings/keys", test_keys);
  g_test_add_func ("/settings/files-from-the-environment", test_files_from_the_environment);
#define STORE_TEST(name, fn) g_test_add (name, Store, NULL, store_set_up, fn, store_tear_down)
  STORE_TEST ("/settings/defaults-and-values", test_defaults_and_values);
  STORE_TEST ("/settings/file-edited-by-hand", test_file_edited_by_hand);
  STORE_TEST ("/settings/unwritable-file-changes-nothing", test_unwritable_file_changes_nothing);
  return g_test_run ();
}
