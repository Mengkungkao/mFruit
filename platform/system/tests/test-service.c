/* The interfaces compiled in, the handlers that must match them, and the
 * errors' D-Bus names. The service itself is tested on a bus by
 * tests/test_system.py. */

#include "service.h"
#include "helpers.h"
#include "resources.h"

static void
test_interfaces_are_the_files (void)
{
  const char *names[] = { SYSTEM_SETTINGS, SYSTEM_POWER, SYSTEM_STORAGE, SYSTEM_PASSCODE, SYSTEM_PEOPLE };
  for (guint i = 0; i < G_N_ELEMENTS (names); i++)
    {
      g_autofree char *resource = g_strdup_printf ("/org/mfruitos/system/%s.xml", names[i]);
      g_autoptr (GBytes) compiled = g_resource_lookup_data (system_get_resource (), resource,
                                                            G_RESOURCE_LOOKUP_FLAGS_NONE, NULL);
      g_autofree char *path = g_strdup_printf ("%s/%s.xml", DBUS_DIR, names[i]);
      g_autofree char *file = read_file (path);
      g_assert_cmpstr (g_bytes_get_data (compiled, NULL), ==, file);
    }
  g_autoptr (GError) error = NULL;
  GDBusInterfaceInfo *settings = system_interface_info (SYSTEM_SETTINGS, &error);
  g_assert_no_error (error);
  g_assert_nonnull (g_dbus_interface_info_lookup_signal (settings, "Changed"));
  GDBusInterfaceInfo *power = system_interface_info (SYSTEM_POWER, &error);
  g_assert_no_error (error);
  g_assert_nonnull (g_dbus_interface_info_lookup_property (power, "RestartNeeded"));
  g_assert_null (system_interface_info ("org.mfruitos.System1.Nothing", &error));
  g_assert_nonnull (error);
  g_dbus_interface_info_unref (settings);
  g_dbus_interface_info_unref (power);
}

static void
test_handlers_must_match_the_interface_files (void)
{
  GDBusInterfaceInfo *infos[6] = { system_interface_info (SYSTEM_SETTINGS, NULL),
                                   system_interface_info (SYSTEM_POWER, NULL),
                                   system_interface_info (SYSTEM_STORAGE, NULL),
                                   system_interface_info (SYSTEM_PASSCODE, NULL),
                                   system_interface_info (SYSTEM_PEOPLE, NULL), NULL };
  g_auto (GStrv) methods = system_service_methods ();
  g_auto (GStrv) properties = system_service_properties ();
  g_autoptr (GError) error = NULL;
  g_assert_true (system_check_handlers (infos, (const char * const *) methods, (const char * const *) properties,
                                        &error));
  g_assert_no_error (error);

  const char *wrong[] = { SYSTEM_SETTINGS ".GetAll", SYSTEM_SETTINGS ".Get", SYSTEM_SETTINGS ".Set",
                          SYSTEM_SETTINGS ".ListTimezones", SYSTEM_SETTINGS ".SetTime",
                          SYSTEM_POWER ".Reboot", SYSTEM_POWER ".Suspend", NULL };
  g_assert_false (system_check_handlers (infos, wrong, (const char * const *) properties, &error));
  g_assert_nonnull (strstr (error->message, "no handler for the method org.mfruitos.System1.Power.PowerOff"));
  g_assert_nonnull (strstr (error->message, "a handler for org.mfruitos.System1.Power.Suspend"));
  g_clear_error (&error);
  const char *none[] = { NULL };
  g_assert_false (system_check_handlers (infos, (const char * const *) methods, none, &error));
  g_assert_nonnull (strstr (error->message, "no handler for the property org.mfruitos.System1.Power.RestartNeeded"));
  for (guint i = 0; infos[i] != NULL; i++)
    g_dbus_interface_info_unref (infos[i]);
}

static void
test_errors_have_their_dbus_names (void)
{
  const struct {
    SystemError code;
    const char *name;
  } errors[] = {
    { SYSTEM_ERROR_INVALID, "org.freedesktop.DBus.Error.InvalidArgs" },
    { SYSTEM_ERROR_ACCESS_DENIED, "org.freedesktop.DBus.Error.AccessDenied" },
    { SYSTEM_ERROR_INTERACTIVE, "org.freedesktop.DBus.Error.InteractiveAuthorizationRequired" },
    { SYSTEM_ERROR_FAILED, "org.freedesktop.DBus.Error.Failed" },
  };
  for (gsize i = 0; i < G_N_ELEMENTS (errors); i++)
    {
      g_autoptr (GError) error = g_error_new_literal (SYSTEM_ERROR, errors[i].code, "message");
      g_assert_cmpstr (system_error_dbus_name (error), ==, errors[i].name);
    }
  g_autoptr (GError) other = g_error_new_literal (G_IO_ERROR, G_IO_ERROR_FAILED, "message");
  g_assert_cmpstr (system_error_dbus_name (other), ==, "org.freedesktop.DBus.Error.Failed");
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/service/interfaces-are-the-files", test_interfaces_are_the_files);
  g_test_add_func ("/service/handlers-must-match-the-interface-files", test_handlers_must_match_the_interface_files);
  g_test_add_func ("/service/errors-have-their-dbus-names", test_errors_have_their_dbus_names);
  return g_test_run ();
}
