/* org.mfruitos.System1 on the system bus.
 *
 * The interfaces are the XML files in platform/dbus/, compiled into the
 * program: GDBus serves the introspection from them and refuses a call
 * whose arguments do not match them. Every method and property in the
 * files must have a handler here, and every handler a method or property
 * in the files, or the service does not start.
 */
#pragma once

#include "config.h"

G_BEGIN_DECLS

/* An interface from XML text, cached for lookups. */
GDBusInterfaceInfo *system_interface_from_xml (const char *xml, const char *name, GError **error);
/* One of the service's interfaces, from its XML file. */
GDBusInterfaceInfo *system_interface_info (const char *name, GError **error);

/* The methods and properties the service handles, as "Interface.Member". */
GStrv system_service_methods (void);
GStrv system_service_properties (void);
/* Whether the handled methods and properties ("Interface.Member") are
 * exactly those of the interfaces (a NULL-ended array); if not, error says
 * what differs. */
gboolean system_check_handlers (GDBusInterfaceInfo * const *infos, const char * const *methods,
                                const char * const *properties, GError **error);

typedef struct SystemService SystemService;

/* The object /org/mfruitos/System1 with both interfaces, on bus; it takes
 * config. After idle_seconds with no call to answer, it calls on_idle
 * (with 0, never). The bus name is the caller's to own. */
SystemService *system_service_new (GDBusConnection *bus, SystemConfig *config, guint idle_seconds,
                                   GSourceFunc on_idle, gpointer data, GError **error);
/* How many calls are being answered. */
guint system_service_busy (SystemService *service);
void system_service_free (SystemService *service);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (SystemService, system_service_free)
/* A line for the log: where raspi-config is, what waits for a restart. */
char *system_service_summary (SystemService *service);

G_END_DECLS
