/* systemd unit names for apps. */

#include "units.h"

static void
assert_text (char *text, const char *expected)
{
  g_assert_cmpstr (text, ==, expected);
  g_free (text);
}

static void
test_unit_names (void)
{
  assert_text (core_unit_escape ("org.thonny.Thonny"), "org.thonny.Thonny");
  assert_text (core_unit_escape ("my-app"), "my\\x2dapp");
  assert_text (core_unit_escape (".hidden"), "\\x2ehidden");
  assert_text (core_unit_escape ("\xc3\xa9t\xc3\xa9"), "\\xc3\\xa9t\\xc3\\xa9");
  assert_text (core_unit_unescape ("\\xc3\\xa9t\\xc3\\xa9-\\x2d"), "\xc3\xa9t\xc3\xa9--");
  assert_text (core_service_name ("my-app.desktop", "ab12"), "app-mfruit-my\\x2dapp@ab12.service");
  assert_text (core_service_name ("org.thonny.Thonny", "ab12"), "app-mfruit-org.thonny.Thonny@ab12.service");
}

static void
test_units_name_their_apps (void)
{
  g_autoptr (GHashTable) known = g_hash_table_new (g_str_hash, g_str_equal);
  const char *ids[] = { "org.thonny.Thonny.desktop", "my-app.desktop", "chromium.desktop",
                        "com.microsoft.VSCode.desktop", "org.gnome.Evolution-alarm-notify.desktop" };
  for (guint i = 0; i < G_N_ELEMENTS (ids); i++)
    g_hash_table_add (known, (gpointer) ids[i]);
  const struct {
    const char *unit;
    const char *app;
  } cases[] = {
    { "app-mfruit-org.thonny.Thonny@ab12cd34.service", "org.thonny.Thonny.desktop" },  /* mfruitos-core */
    { "app-mfruit-my\\x2dapp-1f2e3d.scope", "my-app.desktop" },                          /* the shell */
    { "app-chromium@x.service", "chromium.desktop" },
    { "app-gnome-chromium-4242.scope", "chromium.desktop" },
    { "app-gnome-org.gnome.Evolution\\x2dalarm\\x2dnotify-568454.scope",
      "org.gnome.Evolution-alarm-notify.desktop" },
    { "app-com.microsoft.VSCode-569158.scope", "com.microsoft.VSCode.desktop" },
    { "app-gnome-unknown-1.scope", NULL },
    { "app-flatpak-org.example.Other-1.scope", NULL },
    { "session-2.scope", NULL },
    { "app.slice", NULL },
    { "app-gnome-chromium.slice", NULL },
    { "app-.service", NULL },
    { "app-.scope", NULL },
  };
  for (guint i = 0; i < G_N_ELEMENTS (cases); i++)
    {
      g_test_message ("%s", cases[i].unit);
      g_assert_cmpstr (core_app_of_unit (cases[i].unit, known), ==, cases[i].app);
    }
  assert_text (core_unit_of_path ("/org/freedesktop/systemd1/unit/app_2dmfruit_2dmy_5cx2dapp_40ab_2eservice"),
               "app-mfruit-my\\x2dapp@ab.service");
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/units/names", test_unit_names);
  g_test_add_func ("/units/name-their-apps", test_units_name_their_apps);
  return g_test_run ();
}
