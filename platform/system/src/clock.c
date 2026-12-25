#include "clock.h"

/* 2000-01-01 and 2100-01-01, 00:00 UTC. */
#define FIRST G_GINT64_CONSTANT (946684800000000)
#define AFTER_LAST G_GINT64_CONSTANT (4102444800000000)

/* Starting the time service can take a while on a busy computer. */
#define TIMEOUT_MS 60000

gboolean
system_clock_time_valid (gint64 usec)
{
  return usec >= FIRST && usec < AFTER_LAST;
}

GError *
system_clock_refused (const GError *error)
{
  g_autofree char *name = g_dbus_error_get_remote_error (error);
  if (g_strcmp0 (name, "org.freedesktop.timedate1.AutomaticTimeSyncEnabled") == 0)
    return g_error_new_literal (SYSTEM_ERROR, SYSTEM_ERROR_FAILED,
                                "the clock sets itself from the network: turn networkTime off first");
  g_autoptr (GError) said = g_error_copy (error);
  g_dbus_error_strip_remote_error (said);
  return g_error_new (SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "systemd-timedated refused: %s", said->message);
}

static GVariant *
ask (const SystemConfig *config, const char *interface, const char *method, GVariant *parameters,
     const GVariantType *type, GError **error)
{
  g_autoptr (GVariant) given = g_variant_ref_sink (parameters);
  if (config->bus == NULL)
    {
      g_set_error_literal (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "not on the system bus");
      return NULL;
    }
  g_autoptr (GError) failed = NULL;
  GVariant *answer = g_dbus_connection_call_sync (config->bus, SYSTEM_TIMEDATED, SYSTEM_TIMEDATED_PATH, interface,
                                                  method, given, type, G_DBUS_CALL_FLAGS_NONE, TIMEOUT_MS, NULL,
                                                  &failed);
  if (answer == NULL)
    g_propagate_error (error, system_clock_refused (failed));
  return answer;
}

gboolean
system_clock_read_network (const SystemConfig *config, gboolean *on, GError **error)
{
  g_autoptr (GVariant) answer = ask (config, "org.freedesktop.DBus.Properties", "GetAll",
                                     g_variant_new ("(s)", SYSTEM_TIMEDATED), G_VARIANT_TYPE ("(a{sv})"), error);
  if (answer == NULL)
    return FALSE;
  g_autoptr (GVariant) properties = g_variant_get_child_value (answer, 0);
  gboolean possible = FALSE;
  *on = FALSE;
  g_variant_lookup (properties, "CanNTP", "b", &possible);
  g_variant_lookup (properties, "NTP", "b", on);
  if (possible)
    return TRUE;
  g_set_error_literal (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED,
                       "no service that sets the clock from the network is installed");
  return FALSE;
}

gboolean
system_clock_set_network (const SystemConfig *config, gboolean on, GError **error)
{
  /* Not interactive: polkit has decided. */
  g_autoptr (GVariant) answer = ask (config, SYSTEM_TIMEDATED, "SetNTP", g_variant_new ("(bb)", on, FALSE),
                                     G_VARIANT_TYPE_UNIT, error);
  return answer != NULL;
}
