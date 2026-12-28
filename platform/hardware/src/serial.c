#include "serial.h"

#include <grp.h>
#include <string.h>
#include <unistd.h>

#include <glib/gstdio.h>
#include <gudev/gudev.h>

#define LONGEST_NAME 64

struct HardwareSerial {
  GUdevClient *udev;
  GKeyFile *names;    /* usb-serial.conf */
  GHashTable *ports;  /* port -> HardwarePort */
  HardwarePortFunc added;
  HardwarePortFunc removed;
  gpointer data;
};

static void
port_free (gpointer data)
{
  HardwarePort *port = data;
  g_free (port->port);
  g_free (port->name);
  g_free (port->manufacturer);
  g_free (port->product);
  g_free (port->serial_number);
  g_free (port->vendor_id);
  g_free (port->product_id);
  g_free (port->link);
  g_free (port->group);
  g_free (port->device);
  g_free (port);
}

static gboolean
same (const HardwarePort *a, const HardwarePort *b)
{
  return g_str_equal (a->port, b->port) && g_str_equal (a->name, b->name)
         && g_str_equal (a->manufacturer, b->manufacturer) && g_str_equal (a->product, b->product)
         && g_str_equal (a->link, b->link) && a->usable == b->usable && g_str_equal (a->device, b->device);
}

char *
hardware_one_line (const char *text, guint most)
{
  g_autofree char *valid = g_utf8_make_valid (text != NULL ? text : "", -1);
  g_autoptr (GString) line = g_string_new (NULL);
  guint length = 0;
  gboolean space = FALSE;
  for (const char *c = valid; *c != '\0'; c = g_utf8_next_char (c))
    {
      const gunichar character = g_utf8_get_char (c);
      if (g_unichar_isspace (character) || !g_unichar_isprint (character))
        {
          space = length > 0;
          continue;
        }
      if (length + space >= most)
        {
          g_string_append (line, "…");
          break;
        }
      if (space)
        g_string_append_c (line, ' ');
      g_string_append_unichar (line, character);
      length += 1 + space;
      space = FALSE;
    }
  return g_strdup (line->str);
}

/* The name to show: ours, udev's database's, the device's own. */
static char *
name_of (HardwareSerial *serial, GUdevDevice *tty, const HardwarePort *port)
{
  g_autofree char *ids = g_strconcat (port->vendor_id, ":", port->product_id, NULL);
  g_autofree char *ours = g_key_file_get_string (serial->names, ids, "Name", NULL);
  const char *candidates[] = { ours, g_udev_device_get_property (tty, "ID_MODEL_FROM_DATABASE"), port->product };
  for (guint i = 0; i < G_N_ELEMENTS (candidates); i++)
    {
      char *name = hardware_one_line (candidates[i], LONGEST_NAME);
      if (*name != '\0')
        return name;
      g_free (name);
    }
  return g_strdup ("USB serial device");
}

static char *
link_of (GUdevDevice *tty)
{
  const char *links = g_udev_device_get_property (tty, "DEVLINKS");
  g_auto (GStrv) all = g_strsplit (links != NULL ? links : "", " ", -1);
  for (char **link = all; *link != NULL; link++)
    if (strstr (*link, "/by-id/") != NULL)
      return g_strdup (*link);
  return g_strdup ("");
}

static char *
group_of (const char *path)
{
  GStatBuf status;
  const struct group *group = g_stat (path, &status) == 0 ? getgrgid (status.st_gid) : NULL;
  return g_strdup (group != NULL ? group->gr_name : "");
}

/* The port of a tty device, or NULL if it is not a USB device's. */
static HardwarePort *
port_from (HardwareSerial *serial, GUdevDevice *tty)
{
  const char *path = g_udev_device_get_device_file (tty);
  if (path == NULL || g_strcmp0 (g_udev_device_get_property (tty, "ID_BUS"), "usb") != 0)
    return NULL;
  g_autoptr (GUdevDevice) usb = g_udev_device_get_parent_with_subsystem (tty, "usb", "usb_device");
  if (usb == NULL)
    return NULL;
  const char *vendor = g_udev_device_get_property (tty, "ID_VENDOR_ID");
  const char *product = g_udev_device_get_property (tty, "ID_MODEL_ID");
  HardwarePort *port = g_new0 (HardwarePort, 1);
  port->port = g_strdup (path);
  port->vendor_id = g_strdup (vendor != NULL ? vendor : "");
  port->product_id = g_strdup (product != NULL ? product : "");
  port->manufacturer = hardware_one_line (g_udev_device_get_sysfs_attr (usb, "manufacturer"), LONGEST_NAME);
  port->product = hardware_one_line (g_udev_device_get_sysfs_attr (usb, "product"), LONGEST_NAME);
  port->serial_number = hardware_one_line (g_udev_device_get_sysfs_attr (usb, "serial"), LONGEST_NAME);
  port->name = name_of (serial, tty, port);
  port->link = link_of (tty);
  port->usable = g_access (path, R_OK | W_OK) == 0;
  port->group = group_of (path);
  port->device = g_strjoin (" ", g_udev_device_get_sysfs_path (usb), port->vendor_id, port->product_id,
                            port->serial_number, NULL);
  return port;
}

static void
gone (HardwareSerial *serial, const char *path)
{
  gpointer key, port;
  if (!g_hash_table_steal_extended (serial->ports, path, &key, &port))
    return;
  serial->removed (port, serial->data);
  port_free (port);
}

static void
uevent (GUdevClient *udev, const char *action, GUdevDevice *tty, gpointer data)
{
  HardwareSerial *serial = data;
  const char *path = g_udev_device_get_device_file (tty);
  if (path == NULL)
    return;
  if (g_str_equal (action, "remove"))
    {
      gone (serial, path);
      return;
    }
  HardwarePort *port = port_from (serial, tty);
  if (port == NULL)
    return;
  const HardwarePort *before = g_hash_table_lookup (serial->ports, path);
  if (before != NULL && same (before, port))
    {
      port_free (port);
      return;
    }
  gone (serial, path);
  g_hash_table_insert (serial->ports, port->port, port);
  serial->added (port, serial->data);
}

HardwareSerial *
hardware_serial_new (const char *facts, HardwarePortFunc added, HardwarePortFunc removed, gpointer data)
{
  HardwareSerial *serial = g_new0 (HardwareSerial, 1);
  serial->added = added;
  serial->removed = removed;
  serial->data = data;
  serial->ports = g_hash_table_new_full (g_str_hash, g_str_equal, NULL, port_free);
  serial->names = g_key_file_new ();
  g_autofree char *path = g_build_filename (facts, "usb-serial.conf", NULL);
  g_autoptr (GError) error = NULL;
  if (!g_key_file_load_from_file (serial->names, path, G_KEY_FILE_NONE, &error))
    g_warning ("cannot read %s: %s", path, error->message);

  /* Listen first, then look: one that comes in between is seen twice, not
   * missed. */
  serial->udev = g_udev_client_new ((const char *[]) { "tty", NULL });
  g_signal_connect (serial->udev, "uevent", G_CALLBACK (uevent), serial);
  GList *ttys = g_udev_client_query_by_subsystem (serial->udev, "tty");
  for (GList *tty = ttys; tty != NULL; tty = tty->next)
    {
      HardwarePort *port = port_from (serial, tty->data);
      if (port != NULL)
        g_hash_table_insert (serial->ports, port->port, port);
    }
  g_list_free_full (ttys, g_object_unref);
  return serial;
}

void
hardware_serial_free (HardwareSerial *serial)
{
  g_signal_handlers_disconnect_by_data (serial->udev, serial);
  g_object_unref (serial->udev);
  g_key_file_unref (serial->names);
  g_hash_table_unref (serial->ports);
  g_free (serial);
}

static int
by_port (gconstpointer a, gconstpointer b)
{
  return strcmp (((const HardwarePort *) a)->port, ((const HardwarePort *) b)->port);
}

GPtrArray *
hardware_serial_ports (HardwareSerial *serial)
{
  GPtrArray *ports = g_hash_table_get_values_as_ptr_array (serial->ports);
  g_ptr_array_sort_values (ports, by_port);
  return ports;
}
