/* org.mfruitos.Hardware1 on the session bus.
 *
 * The interfaces are the XML files in platform/dbus/, compiled into the
 * program: GDBus serves the introspection from them and refuses a call whose
 * arguments do not match them. Every method and property in the files must
 * have a handler here, and every handler a method or property in the files,
 * or the service does not start.
 */
#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

#define HARDWARE_BUS_NAME "org.mfruitos.Hardware1"
#define HARDWARE_OBJECT_PATH "/org/mfruitos/Hardware1"
#define HARDWARE_BOARD "org.mfruitos.Hardware1.Board"
#define HARDWARE_SERIAL "org.mfruitos.Hardware1.Serial"

typedef struct HardwareService HardwareService;

/* The object /org/mfruitos/Hardware1 on bus. root is put before every path
 * that is read ("" but in tests); data is the folder with the facts about
 * boards; a device that is back within return_ms is not announced again. The
 * bus name is the caller's to own. */
HardwareService *hardware_service_new (GDBusConnection *bus, const char *root, const char *data, guint return_ms,
                                       GError **error);
void hardware_service_free (HardwareService *service);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (HardwareService, hardware_service_free)
/* A line for the log. */
char *hardware_service_summary (HardwareService *service);

G_END_DECLS
