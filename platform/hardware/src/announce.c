#include "announce.h"

#include <string.h>

/* A device's ports come one after another: wait for the rest. */
#define SETTLE_MS 400
#define NOTIFICATIONS "org.freedesktop.Notifications"
/* A notification service that does not answer. */
#define TIMEOUT_MS 5000

struct HardwareAnnouncer {
  GDBusConnection *bus;
  GCancellable *cancellable;
  guint watch;
  char *icon;
  gint64 return_us;
  GHashTable *devices;  /* HardwarePort's device -> Device */
};

typedef struct {
  HardwareAnnouncer *announcer;
  char *name;
  char *refusal;        /* why the person may not use it, or "" */
  GPtrArray *ports;     /* the ports that are there */
  gint64 left;          /* when the last one went; 0: never */
  gboolean returned;    /* it came back at once */
  guint settle;
  char *shown;          /* the last notification's text, or what it would be
                         * for a device that was there from the start */
  guint32 notification; /* ... and its ID, 0 when there was none */
} Device;

static void
device_free (gpointer data)
{
  Device *device = data;
  g_clear_handle_id (&device->settle, g_source_remove);
  g_ptr_array_unref (device->ports);
  g_free (device->name);
  g_free (device->refusal);
  g_free (device->shown);
  g_free (device);
}

static int
compare_strings (gconstpointer a, gconstpointer b)
{
  return strcmp (a, b);
}

/* The notification's text: the ports there are, and why they are no use. */
static char *
text_of (Device *device)
{
  g_ptr_array_sort_values (device->ports, compare_strings);
  g_autoptr (GString) text = g_string_new (device->ports->len == 1 ? "Port: " : "Ports: ");
  for (guint i = 0; i < device->ports->len; i++)
    g_string_append_printf (text, "%s%s", i > 0 ? ", " : "", (char *) g_ptr_array_index (device->ports, i));
  if (*device->refusal != '\0')
    g_string_append_printf (text, "\n%s", device->refusal);
  return g_strdup (text->str);
}

static void
notified (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) reply = g_dbus_connection_call_finish (G_DBUS_CONNECTION (source), result, &error);
  if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    return;  /* the device is gone, with its announcer */
  Device *device = data;
  if (reply != NULL)
    g_variant_get (reply, "(u)", &device->notification);
  else
    g_warning ("no notification for %s: %s", device->name, error->message);
}

static gboolean
announce (gpointer data)
{
  Device *device = data;
  HardwareAnnouncer *announcer = device->announcer;
  device->settle = 0;
  if (device->ports->len == 0)
    return G_SOURCE_REMOVE;
  g_autofree char *body = text_of (device);
  if (device->returned && g_strcmp0 (body, device->shown) == 0)
    {
      g_debug ("%s is back: not announced again", device->name);
      return G_SOURCE_REMOVE;
    }
  g_free (device->shown);
  device->shown = g_strdup (body);

  g_autofree char *summary = g_strdup_printf ("%s connected", device->name);
  g_info ("%s (%s)", summary, body);
  GVariantBuilder hints;
  g_variant_builder_init (&hints, G_VARIANT_TYPE_VARDICT);
  g_variant_builder_add (&hints, "{sv}", "category", g_variant_new_string ("device.added"));
  g_dbus_connection_call (announcer->bus, NOTIFICATIONS, "/org/freedesktop/Notifications", NOTIFICATIONS, "Notify",
                          g_variant_new ("(susss@asa{sv}i)", "USB", device->notification, announcer->icon, summary,
                                         body, g_variant_new_strv (NULL, 0), &hints, -1),
                          G_VARIANT_TYPE ("(u)"), G_DBUS_CALL_FLAGS_NONE, TIMEOUT_MS, announcer->cancellable,
                          notified, device);
  return G_SOURCE_REMOVE;
}

/* The shell stopped, or was never there. The next one numbers its
 * notifications from the start, and an old ID could be another app's. */
static void
notifications_gone (GDBusConnection *bus, const char *name, gpointer data)
{
  HardwareAnnouncer *announcer = data;
  GHashTableIter devices;
  gpointer device;
  g_hash_table_iter_init (&devices, announcer->devices);
  while (g_hash_table_iter_next (&devices, NULL, &device))
    ((Device *) device)->notification = 0;
}

HardwareAnnouncer *
hardware_announcer_new (GDBusConnection *bus, const char *icon, guint return_ms)
{
  HardwareAnnouncer *announcer = g_new0 (HardwareAnnouncer, 1);
  announcer->bus = g_object_ref (bus);
  announcer->cancellable = g_cancellable_new ();
  announcer->icon = g_strdup (icon);
  announcer->return_us = (gint64) return_ms * 1000;
  announcer->devices = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, device_free);
  announcer->watch = g_bus_watch_name_on_connection (bus, NOTIFICATIONS, G_BUS_NAME_WATCHER_FLAGS_NONE, NULL,
                                                     notifications_gone, announcer, NULL);
  return announcer;
}

void
hardware_announcer_free (HardwareAnnouncer *announcer)
{
  g_bus_unwatch_name (announcer->watch);
  g_cancellable_cancel (announcer->cancellable);
  g_object_unref (announcer->cancellable);
  g_hash_table_unref (announcer->devices);
  g_free (announcer->icon);
  g_object_unref (announcer->bus);
  g_free (announcer);
}

static Device *
add_port (HardwareAnnouncer *announcer, const HardwarePort *port)
{
  Device *device = g_hash_table_lookup (announcer->devices, port->device);
  if (device == NULL)
    {
      device = g_new0 (Device, 1);
      device->announcer = announcer;
      device->ports = g_ptr_array_new_with_free_func (g_free);
      g_hash_table_insert (announcer->devices, g_strdup (port->device), device);
    }
  g_free (device->name);
  device->name = g_strdup (port->name);
  g_free (device->refusal);
  device->refusal = port->usable          ? g_strdup ("")
                    : *port->group != '\0' ? g_strdup_printf (
                          "You cannot use it yet: you are not in the group %s.", port->group)
                                           : g_strdup ("You cannot use it.");
  if (device->ports->len == 0)
    device->returned = device->left != 0 && g_get_monotonic_time () - device->left < announcer->return_us;
  g_ptr_array_add (device->ports, g_strdup (port->port));
  return device;
}

void
hardware_announcer_there (HardwareAnnouncer *announcer, const HardwarePort *port)
{
  Device *device = add_port (announcer, port);
  g_free (device->shown);
  device->shown = text_of (device);
}

void
hardware_announcer_plugged (HardwareAnnouncer *announcer, const HardwarePort *port)
{
  Device *device = add_port (announcer, port);
  if (device->settle == 0)
    device->settle = g_timeout_add (SETTLE_MS, announce, device);
}

void
hardware_announcer_unplugged (HardwareAnnouncer *announcer, const HardwarePort *port)
{
  Device *device = g_hash_table_lookup (announcer->devices, port->device);
  guint place;
  if (device == NULL
      || !g_ptr_array_find_with_equal_func (device->ports, port->port, g_str_equal, &place))
    return;
  g_ptr_array_remove_index (device->ports, place);
  if (device->ports->len == 0)
    device->left = g_get_monotonic_time ();
}
