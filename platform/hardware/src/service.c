#include "service.h"

#include "announce.h"
#include "board.h"
#include "resources.h"
#include "serial.h"

#include <string.h>

/* mfruitos-system, for the one interface the kernel does not show. It runs
 * raspi-config, which takes a moment on a Raspberry Pi. */
#define SYSTEM_NAME "org.mfruitos.System1"
#define SYSTEM_PATH "/org/mfruitos/System1"
#define SYSTEM_SETTINGS "org.mfruitos.System1.Settings"
#define SYSTEM_TIMEOUT_MS 10000

static const char *const INTERFACES[] = { HARDWARE_BOARD, HARDWARE_SERIAL };

struct HardwareService {
  GDBusConnection *bus;
  GDBusInterfaceInfo *infos[G_N_ELEMENTS (INTERFACES)];
  guint registrations[G_N_ELEMENTS (INTERFACES)];
  HardwareBoard *board;
  HardwareSerial *serial;
  HardwareAnnouncer *announcer;
};

/* The board -------------------------------------------------------------------- */

static GVariant *
model_property (HardwareService *service)
{
  return g_variant_new_string (service->board->model);
}

static GVariant *
profile_property (HardwareService *service)
{
  return g_variant_new_string (service->board->profile);
}

static GVariant *
memory_property (HardwareService *service)
{
  return g_variant_new_uint64 (service->board->memory);
}

static void
get_header (HardwareService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  GVariantBuilder pins;
  g_variant_builder_init (&pins, G_VARIANT_TYPE ("aa{sv}"));
  for (guint i = 0; i < service->board->header->len; i++)
    {
      const HardwarePin *pin = g_ptr_array_index (service->board->header, i);
      g_variant_builder_open (&pins, G_VARIANT_TYPE_VARDICT);
      g_variant_builder_add (&pins, "{sv}", "pin", g_variant_new_uint32 (pin->number));
      g_variant_builder_add (&pins, "{sv}", "name", g_variant_new_string (pin->name));
      g_variant_builder_add (&pins, "{sv}", "gpio", g_variant_new_int32 (pin->gpio));
      g_variant_builder_add (&pins, "{sv}", "functions",
                             g_variant_new_strv ((const char * const *) pin->functions, -1));
      g_variant_builder_close (&pins);
    }
  g_dbus_method_invocation_return_value (invocation, g_variant_new ("(aa{sv})", &pins));
}

/* Answers GetInterfaces: the buses as they are now, and the camera setting
 * if it is known (a boolean; NULL otherwise). */
static void
return_interfaces (HardwareService *service, GVariant *camera, GDBusMethodInvocation *invocation)
{
  GVariantBuilder interfaces;
  g_variant_builder_init (&interfaces, G_VARIANT_TYPE ("a{sa{sv}}"));
  GHashTableIter buses;
  gpointer bus;
  g_hash_table_iter_init (&buses, service->board->buses);
  while (g_hash_table_iter_next (&buses, &bus, NULL))
    {
      g_auto (GStrv) nodes = hardware_board_nodes (service->board, bus);
      GVariantBuilder one;
      g_variant_builder_init (&one, G_VARIANT_TYPE_VARDICT);
      g_variant_builder_add (&one, "{sv}", "on", g_variant_new_boolean (nodes[0] != NULL));
      g_variant_builder_add (&one, "{sv}", "devices", g_variant_new_strv ((const char * const *) nodes, -1));
      g_variant_builder_add (&interfaces, "{sa{sv}}", bus, &one);
    }
  if (camera != NULL)
    {
      GVariantBuilder one;
      g_variant_builder_init (&one, G_VARIANT_TYPE_VARDICT);
      g_variant_builder_add (&one, "{sv}", "on", camera);
      g_variant_builder_add (&interfaces, "{sa{sv}}", "camera", &one);
    }
  g_dbus_method_invocation_return_value (invocation, g_variant_new ("(a{sa{sv}})", &interfaces));
}

typedef struct {
  HardwareService *service;
  GDBusMethodInvocation *invocation;
} Request;

static void
camera_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autofree Request *request = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) reply = g_dbus_connection_call_finish (G_DBUS_CONNECTION (source), result, &error);
  g_autoptr (GVariant) camera = NULL;
  if (reply != NULL)
    g_variant_get (reply, "(v)", &camera);
  else
    g_debug ("the camera setting is not known: %s", error->message);
  if (camera != NULL && !g_variant_is_of_type (camera, G_VARIANT_TYPE_BOOLEAN))
    g_clear_pointer (&camera, g_variant_unref);
  return_interfaces (request->service, camera, request->invocation);
}

static void
system_bus_there (GObject *source, GAsyncResult *result, gpointer data)
{
  Request *request = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (GDBusConnection) system = g_bus_get_finish (result, &error);
  if (system == NULL)
    {
      g_debug ("the camera setting is not known: %s", error->message);
      return_interfaces (request->service, NULL, request->invocation);
      g_free (request);
      return;
    }
  /* The person's session does not need the system bus to go on. */
  g_dbus_connection_set_exit_on_close (system, FALSE);
  g_dbus_connection_call (system, SYSTEM_NAME, SYSTEM_PATH, SYSTEM_SETTINGS, "Get", g_variant_new ("(s)", "camera"),
                          G_VARIANT_TYPE ("(v)"), G_DBUS_CALL_FLAGS_NONE, SYSTEM_TIMEOUT_MS, NULL, camera_answered,
                          request);
}

static void
get_interfaces (HardwareService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  if (*service->board->profile == '\0')
    {
      return_interfaces (service, NULL, invocation);
      return;
    }
  Request *request = g_new0 (Request, 1);
  request->service = service;
  request->invocation = invocation;
  g_bus_get (G_BUS_TYPE_SYSTEM, NULL, system_bus_there, request);
}

/* USB serial devices ----------------------------------------------------------- */

static GVariant *
describe (const HardwarePort *port)
{
  const struct { const char *key; const char *value; } TEXTS[] = {
    { "port", port->port },
    { "name", port->name },
    { "manufacturer", port->manufacturer },
    { "product", port->product },
    { "serialNumber", port->serial_number },
    { "vendorId", port->vendor_id },
    { "productId", port->product_id },
    { "link", port->link },
  };
  GVariantBuilder device;
  g_variant_builder_init (&device, G_VARIANT_TYPE_VARDICT);
  for (guint i = 0; i < G_N_ELEMENTS (TEXTS); i++)
    g_variant_builder_add (&device, "{sv}", TEXTS[i].key, g_variant_new_string (TEXTS[i].value));
  g_variant_builder_add (&device, "{sv}", "usable", g_variant_new_boolean (port->usable));
  return g_variant_builder_end (&device);
}

static GVariant *
devices_property (HardwareService *service)
{
  g_autoptr (GPtrArray) ports = hardware_serial_ports (service->serial);
  GVariantBuilder devices;
  g_variant_builder_init (&devices, G_VARIANT_TYPE ("aa{sv}"));
  for (guint i = 0; i < ports->len; i++)
    g_variant_builder_add_value (&devices, describe (g_ptr_array_index (ports, i)));
  return g_variant_builder_end (&devices);
}

static void
emit (HardwareService *service, const char *interface, const char *signal, GVariant *parameters)
{
  g_autoptr (GError) error = NULL;
  if (!g_dbus_connection_emit_signal (service->bus, NULL, HARDWARE_OBJECT_PATH, interface, signal, parameters,
                                      &error))
    g_warning ("cannot send %s.%s: %s", interface, signal, error->message);
}

static void
emit_devices (HardwareService *service)
{
  GVariantBuilder changed;
  g_variant_builder_init (&changed, G_VARIANT_TYPE_VARDICT);
  g_variant_builder_add (&changed, "{sv}", "Devices", devices_property (service));
  emit (service, "org.freedesktop.DBus.Properties", "PropertiesChanged",
        g_variant_new ("(sa{sv}as)", HARDWARE_SERIAL, &changed, NULL));
}

static void
port_added (const HardwarePort *port, gpointer data)
{
  HardwareService *service = data;
  g_info ("%s: %s (%s:%s)", port->port, port->name, port->vendor_id, port->product_id);
  emit (service, HARDWARE_SERIAL, "DeviceAdded", g_variant_new ("(@a{sv})", describe (port)));
  emit_devices (service);
  hardware_announcer_plugged (service->announcer, port);
}

static void
port_removed (const HardwarePort *port, gpointer data)
{
  HardwareService *service = data;
  g_info ("%s: gone", port->port);
  emit (service, HARDWARE_SERIAL, "DeviceRemoved", g_variant_new ("(s)", port->port));
  emit_devices (service);
  hardware_announcer_unplugged (service->announcer, port);
}

/* D-Bus ------------------------------------------------------------------------ */

static const struct {
  const char *interface;
  const char *name;
  void (*handle) (HardwareService *service, GVariant *parameters, GDBusMethodInvocation *invocation);
} METHODS[] = {
  { HARDWARE_BOARD, "GetHeader", get_header },
  { HARDWARE_BOARD, "GetInterfaces", get_interfaces },
};

static const struct {
  const char *interface;
  const char *name;
  GVariant *(*get) (HardwareService *service);
} PROPERTIES[] = {
  { HARDWARE_BOARD, "Model", model_property },
  { HARDWARE_BOARD, "Profile", profile_property },
  { HARDWARE_BOARD, "Memory", memory_property },
  { HARDWARE_SERIAL, "Devices", devices_property },
};

/* Whether the handlers are exactly the methods and properties of the
 * interface files. */
static gboolean
check_handlers (HardwareService *service, GError **error)
{
  g_autoptr (GHashTable) handled = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  for (guint i = 0; i < G_N_ELEMENTS (METHODS); i++)
    g_hash_table_add (handled, g_strdup_printf ("%s.%s()", METHODS[i].interface, METHODS[i].name));
  for (guint i = 0; i < G_N_ELEMENTS (PROPERTIES); i++)
    g_hash_table_add (handled, g_strdup_printf ("%s.%s", PROPERTIES[i].interface, PROPERTIES[i].name));

  g_autoptr (GPtrArray) declared = g_ptr_array_new_with_free_func (g_free);
  for (guint i = 0; i < G_N_ELEMENTS (INTERFACES); i++)
    {
      for (GDBusMethodInfo **m = service->infos[i]->methods; m != NULL && *m != NULL; m++)
        g_ptr_array_add (declared, g_strdup_printf ("%s.%s()", INTERFACES[i], (*m)->name));
      for (GDBusPropertyInfo **p = service->infos[i]->properties; p != NULL && *p != NULL; p++)
        g_ptr_array_add (declared, g_strdup_printf ("%s.%s", INTERFACES[i], (*p)->name));
    }
  for (guint i = 0; i < declared->len; i++)
    if (!g_hash_table_remove (handled, g_ptr_array_index (declared, i)))
      {
        g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "no handler for %s",
                     (char *) g_ptr_array_index (declared, i));
        return FALSE;
      }
  if (g_hash_table_size (handled) > 0)
    {
      g_autofree gpointer *left = g_hash_table_get_keys_as_array (handled, NULL);
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "a handler for %s, which is in no interface file",
                   (char *) left[0]);
      return FALSE;
    }
  return TRUE;
}

static GDBusInterfaceInfo *
interface_info (const char *name, GError **error)
{
  g_autofree char *path = g_strdup_printf ("/org/mfruitos/hardware/%s.xml", name);
  g_autoptr (GBytes) xml = g_resource_lookup_data (hardware_get_resource (), path, G_RESOURCE_LOOKUP_FLAGS_NONE, error);
  if (xml == NULL)
    return NULL;
  /* Resource data ends with a NUL. */
  g_autoptr (GDBusNodeInfo) node = g_dbus_node_info_new_for_xml (g_bytes_get_data (xml, NULL), error);
  if (node == NULL)
    return NULL;
  GDBusInterfaceInfo *info = g_dbus_node_info_lookup_interface (node, name);
  if (info == NULL)
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "%s.xml has no interface %s", name, name);
      return NULL;
    }
  return g_dbus_interface_info_ref (info);
}

static void
method_call (GDBusConnection *bus, const char *sender, const char *path, const char *interface, const char *method,
             GVariant *parameters, GDBusMethodInvocation *invocation, gpointer data)
{
  for (guint i = 0; i < G_N_ELEMENTS (METHODS); i++)
    if (g_str_equal (METHODS[i].interface, interface) && g_str_equal (METHODS[i].name, method))
      METHODS[i].handle (data, parameters, invocation);
}

static GVariant *
get_property (GDBusConnection *bus, const char *sender, const char *path, const char *interface, const char *name,
              GError **error, gpointer data)
{
  for (guint i = 0; i < G_N_ELEMENTS (PROPERTIES); i++)
    if (g_str_equal (PROPERTIES[i].interface, interface) && g_str_equal (PROPERTIES[i].name, name))
      return PROPERTIES[i].get (data);
  g_set_error (error, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_PROPERTY, "no property %s", name);
  return NULL;
}

static const GDBusInterfaceVTable VTABLE = { method_call, get_property, NULL, { 0 } };

/* The service ------------------------------------------------------------------ */

HardwareService *
hardware_service_new (GDBusConnection *bus, const char *root, const char *data, guint return_ms,
                      GError **error)
{
  g_autoptr (HardwareService) service = g_new0 (HardwareService, 1);
  service->bus = g_object_ref (bus);
  for (guint i = 0; i < G_N_ELEMENTS (INTERFACES); i++)
    if ((service->infos[i] = interface_info (INTERFACES[i], error)) == NULL)
      return NULL;
  if (!check_handlers (service, error))
    return NULL;
  service->board = hardware_board_new (root, data);
  g_autofree char *icon = g_build_filename (data, "board.svg", NULL);
  service->announcer = hardware_announcer_new (bus, icon, return_ms);
  service->serial = hardware_serial_new (data, port_added, port_removed, service);
  g_autoptr (GPtrArray) there = hardware_serial_ports (service->serial);
  for (guint i = 0; i < there->len; i++)
    hardware_announcer_there (service->announcer, g_ptr_array_index (there, i));
  for (guint i = 0; i < G_N_ELEMENTS (INTERFACES); i++)
    {
      service->registrations[i] = g_dbus_connection_register_object (bus, HARDWARE_OBJECT_PATH, service->infos[i],
                                                                     &VTABLE, service, NULL, error);
      if (service->registrations[i] == 0)
        return NULL;
    }
  return g_steal_pointer (&service);
}

void
hardware_service_free (HardwareService *service)
{
  for (guint i = 0; i < G_N_ELEMENTS (INTERFACES); i++)
    {
      if (service->registrations[i] != 0)
        g_dbus_connection_unregister_object (service->bus, service->registrations[i]);
      g_clear_pointer (&service->infos[i], g_dbus_interface_info_unref);
    }
  g_clear_pointer (&service->serial, hardware_serial_free);
  g_clear_pointer (&service->announcer, hardware_announcer_free);
  g_clear_pointer (&service->board, hardware_board_free);
  g_object_unref (service->bus);
  g_free (service);
}

char *
hardware_service_summary (HardwareService *service)
{
  const HardwareBoard *board = service->board;
  g_autoptr (GPtrArray) ports = hardware_serial_ports (service->serial);
  return g_strdup_printf ("%s, %s, %u USB serial ports", *board->model != '\0' ? board->model : "a board with no name",
                          *board->profile != '\0' ? board->profile : "no profile for it", ports->len);
}
