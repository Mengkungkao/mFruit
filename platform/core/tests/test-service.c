/* The interfaces compiled in, and the handlers that must match them. The
 * service itself is tested on a bus by tests/test_core.py. */

#include "service.h"
#include "helpers.h"
#include "resources.h"

static void
test_interfaces_are_the_files (void)
{
  const char *names[] = { CORE_APPS, CORE_SETTINGS };
  for (guint i = 0; i < G_N_ELEMENTS (names); i++)
    {
      g_autofree char *resource = g_strdup_printf ("/org/mfruitos/core/%s.xml", names[i]);
      g_autoptr (GBytes) compiled = g_resource_lookup_data (core_get_resource (), resource,
                                                            G_RESOURCE_LOOKUP_FLAGS_NONE, NULL);
      g_autofree char *path = g_strdup_printf ("%s/%s.xml", DBUS_DIR, names[i]);
      g_autofree char *file = read_file (path);
      g_assert_cmpstr (g_bytes_get_data (compiled, NULL), ==, file);
    }
  g_autoptr (GError) error = NULL;
  GDBusInterfaceInfo *apps = core_interface_info (CORE_APPS, &error);
  g_assert_no_error (error);
  g_assert_nonnull (g_dbus_interface_info_lookup_property (apps, "Running"));
  g_assert_nonnull (g_dbus_interface_info_lookup_signal (apps, "AppsChanged"));
  GDBusInterfaceInfo *settings = core_interface_info (CORE_SETTINGS, &error);
  g_assert_no_error (error);
  g_assert_nonnull (g_dbus_interface_info_lookup_signal (settings, "Changed"));
  g_assert_null (core_interface_info ("org.mfruitos.Core1.Nothing", &error));
  g_assert_nonnull (error);
  g_dbus_interface_info_unref (apps);
  g_dbus_interface_info_unref (settings);
}

static void
test_handlers_must_match_the_interface_files (void)
{
  GDBusInterfaceInfo *infos[3] = { core_interface_info (CORE_APPS, NULL), core_interface_info (CORE_SETTINGS, NULL),
                                   NULL };
  g_auto (GStrv) methods = core_service_methods ();
  g_auto (GStrv) properties = core_service_properties ();
  g_autoptr (GError) error = NULL;
  g_assert_true (core_check_handlers (infos, (const char * const *) methods, (const char * const *) properties,
                                      &error));
  g_assert_no_error (error);

  const char *wrong[] = { CORE_APPS ".List", CORE_APPS ".Get", CORE_APPS ".Launch", CORE_APPS ".LaunchUris",
                          CORE_APPS ".Extra", CORE_SETTINGS ".Get", CORE_SETTINGS ".Set", CORE_SETTINGS ".List",
                          NULL };
  g_assert_false (core_check_handlers (infos, wrong, (const char * const *) properties, &error));
  g_assert_nonnull (strstr (error->message, "no handler for the method org.mfruitos.Core1.Settings.Reset"));
  g_assert_nonnull (strstr (error->message, "a handler for org.mfruitos.Core1.Apps.Extra"));
  g_clear_error (&error);
  const char *none[] = { NULL };
  g_assert_false (core_check_handlers (infos, (const char * const *) methods, none, &error));
  g_assert_nonnull (strstr (error->message, "no handler for the property org.mfruitos.Core1.Apps.Running"));
  for (guint i = 0; infos[i] != NULL; i++)
    g_dbus_interface_info_unref (infos[i]);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/service/interfaces-are-the-files", test_interfaces_are_the_files);
  g_test_add_func ("/service/handlers-must-match-the-interface-files", test_handlers_must_match_the_interface_files);
  return g_test_run ();
}
