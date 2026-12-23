/* org.mfruitos.Core1 on the session bus.
 *
 * The interfaces are the XML files in platform/dbus/, compiled into the
 * program: GDBus serves the introspection from them and refuses a call
 * whose arguments do not match them. Every method and property in the
 * files must have a handler here, and every handler a method or property
 * in the files, or the service does not start.
 */
#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

#define CORE_BUS_NAME "org.mfruitos.Core1"
#define CORE_OBJECT_PATH "/org/mfruitos/Core1"
#define CORE_APPS "org.mfruitos.Core1.Apps"
#define CORE_SETTINGS "org.mfruitos.Core1.Settings"
#define CORE_ERROR "org.mfruitos.Core1.Error."

/* An interface from XML text, cached for lookups. */
GDBusInterfaceInfo *core_interface_from_xml (const char *xml, const char *name, GError **error);
/* One of the service's interfaces, from its XML file. */
GDBusInterfaceInfo *core_interface_info (const char *name, GError **error);

/* The methods and properties the service handles, as "Interface.Member". */
GStrv core_service_methods (void);
GStrv core_service_properties (void);
/* Whether the handled methods and properties ("Interface.Member") are
 * exactly those of the interfaces (a NULL-ended array); if not, error says
 * what differs. */
gboolean core_check_handlers (GDBusInterfaceInfo * const *infos, const char * const *methods,
                              const char * const *properties, GError **error);

typedef struct CoreService CoreService;

/* The object /org/mfruitos/Core1 with both interfaces, on bus, for the
 * environment envp. The bus name is the caller's to own. */
CoreService *core_service_new (GDBusConnection *bus, const char * const *envp, GError **error);
void core_service_free (CoreService *service);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (CoreService, core_service_free)
/* A line for the log: how many apps, how many run, how many settings. */
char *core_service_summary (CoreService *service);

G_END_DECLS
