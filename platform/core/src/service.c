#include "service.h"

#include "desktop.h"
#include "launcher.h"
#include "resources.h"
#include "settings.h"

#include <string.h>

#define INVALID_ARGS "org.freedesktop.DBus.Error.InvalidArgs"
#define FAILED "org.freedesktop.DBus.Error.Failed"
#define PROPERTIES "org.freedesktop.DBus.Properties"
/* Desktop files come in groups when a package is installed: wait for the
 * rest. */
#define RESCAN_DELAY_MS 300
#define SETTINGS_DELAY_MS 100

struct CoreService {
  GDBusConnection *bus;
  GDBusInterfaceInfo *infos[3];  /* NULL-ended */
  CoreApps *apps;
  GHashTable *known;             /* the installed apps' IDs */
  CoreLauncher *launcher;
  GStrv running;                 /* the IDs of the apps that run, sorted */
  CoreSettings *settings;
  GPtrArray *app_monitors;
  GPtrArray *settings_monitors;
  guint rescan;
  guint reload;
  guint registrations[2];
};

static const char *const INTERFACES[] = { CORE_APPS, CORE_SETTINGS };

/* The interfaces ---------------------------------------------------------------- */

GDBusInterfaceInfo *
core_interface_from_xml (const char *xml, const char *name, GError **error)
{
  g_autoptr (GDBusNodeInfo) node = g_dbus_node_info_new_for_xml (xml, error);
  if (node == NULL)
    return NULL;
  GDBusInterfaceInfo *info = g_dbus_node_info_lookup_interface (node, name);
  if (info == NULL)
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "%s.xml has no interface %s", name, name);
      return NULL;
    }
  g_dbus_interface_info_cache_build (info);
  return g_dbus_interface_info_ref (info);
}

GDBusInterfaceInfo *
core_interface_info (const char *name, GError **error)
{
  g_autofree char *path = g_strdup_printf ("/org/mfruitos/core/%s.xml", name);
  g_autoptr (GBytes) xml = g_resource_lookup_data (core_get_resource (), path, G_RESOURCE_LOOKUP_FLAGS_NONE,
                                                   error);
  if (xml == NULL)
    return NULL;
  /* Resource data ends with a NUL. */
  return core_interface_from_xml (g_bytes_get_data (xml, NULL), name, error);
}

static GStrv
members_of (GDBusInterfaceInfo * const *infos, gboolean methods)
{
  g_autoptr (GStrvBuilder) members = g_strv_builder_new ();
  for (GDBusInterfaceInfo * const *info = infos; *info != NULL; info++)
    if (methods)
      for (GDBusMethodInfo **m = (*info)->methods; m != NULL && *m != NULL; m++)
        g_strv_builder_take (members, g_strdup_printf ("%s.%s", (*info)->name, (*m)->name));
    else
      for (GDBusPropertyInfo **p = (*info)->properties; p != NULL && *p != NULL; p++)
        g_strv_builder_take (members, g_strdup_printf ("%s.%s", (*info)->name, (*p)->name));
  return g_strv_builder_end (members);
}

static void
differences (GString *problems, const char *what, const char * const *declared, const char * const *handled)
{
  for (const char * const *m = declared; *m != NULL; m++)
    if (!g_strv_contains (handled, *m))
      g_string_append_printf (problems, "%sno handler for the %s %s", problems->len > 0 ? "; " : "", what, *m);
  for (const char * const *m = handled; *m != NULL; m++)
    if (!g_strv_contains (declared, *m))
      g_string_append_printf (problems, "%sa handler for %s, which is not in the %ss of the XML",
                              problems->len > 0 ? "; " : "", *m, what);
}

gboolean
core_check_handlers (GDBusInterfaceInfo * const *infos, const char * const *methods,
                     const char * const *properties, GError **error)
{
  g_auto (GStrv) declared_methods = members_of (infos, TRUE);
  g_auto (GStrv) declared_properties = members_of (infos, FALSE);
  g_autoptr (GString) problems = g_string_new (NULL);
  differences (problems, "method", (const char * const *) declared_methods, methods);
  differences (problems, "property", (const char * const *) declared_properties, properties);
  if (problems->len == 0)
    return TRUE;
  g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, problems->str);
  return FALSE;
}

/* Answers --------------------------------------------------------------------- */

static void
return_setting_error (GDBusMethodInvocation *invocation, GError *error)
{
  const char *name = FAILED;
  if (error->domain == CORE_SETTING_ERROR)
    switch ((CoreSettingError) error->code)
      {
      case CORE_SETTING_ERROR_INVALID: name = INVALID_ARGS; break;
      case CORE_SETTING_ERROR_NOT_SET: name = CORE_ERROR "NotSet"; break;
      case CORE_SETTING_ERROR_WRONG_TYPE: name = CORE_ERROR "WrongType"; break;
      case CORE_SETTING_ERROR_FAILED: name = FAILED; break;
      }
  g_dbus_method_invocation_return_dbus_error (invocation, name, error->message);
}

static void
emit (CoreService *service, const char *interface, const char *signal, GVariant *parameters)
{
  g_autoptr (GError) error = NULL;
  if (!g_dbus_connection_emit_signal (service->bus, NULL, CORE_OBJECT_PATH, interface, signal, parameters, &error))
    g_warning ("cannot send %s.%s: %s", interface, signal, error->message);
}

/* Apps --------------------------------------------------------------------------- */

static GVariant *
strv_or_empty (char **strv)
{
  return g_variant_new_strv ((const char * const *) strv, -1);
}

static GVariant *
describe (CoreService *service, CoreDesktopEntry *entry, gboolean with_running)
{
  GVariantBuilder app;
  g_variant_builder_init (&app, G_VARIANT_TYPE_VARDICT);
  g_variant_builder_add (&app, "{sv}", "id", g_variant_new_string (entry->id));
  g_variant_builder_add (&app, "{sv}", "name", g_variant_new_string (entry->name));
  g_variant_builder_add (&app, "{sv}", "genericName", g_variant_new_string (entry->generic_name));
  g_variant_builder_add (&app, "{sv}", "comment", g_variant_new_string (entry->comment));
  g_variant_builder_add (&app, "{sv}", "icon", g_variant_new_string (entry->icon));
  g_variant_builder_add (&app, "{sv}", "keywords", strv_or_empty (entry->keywords));
  g_variant_builder_add (&app, "{sv}", "categories", strv_or_empty (entry->categories));
  g_variant_builder_add (&app, "{sv}", "terminal", g_variant_new_boolean (entry->terminal));
  g_variant_builder_add (&app, "{sv}", "noDisplay", g_variant_new_boolean (entry->no_display));
  if (with_running)
    g_variant_builder_add (&app, "{sv}", "running",
                           g_variant_new_boolean (g_strv_contains ((const char * const *) service->running,
                                                                   entry->id)));
  return g_variant_builder_end (&app);
}

static GVariant *
shown_apps (CoreService *service, gboolean with_running)
{
  g_autoptr (GPtrArray) shown = core_apps_shown (service->apps);
  GVariantBuilder apps;
  g_variant_builder_init (&apps, G_VARIANT_TYPE ("aa{sv}"));
  for (guint i = 0; i < shown->len; i++)
    g_variant_builder_add_value (&apps, describe (service, g_ptr_array_index (shown, i), with_running));
  return g_variant_builder_end (&apps);
}

static CoreDesktopEntry *
find (CoreService *service, const char *app_id, GDBusMethodInvocation *invocation)
{
  CoreDesktopEntry *entry = core_apps_find (service->apps, app_id);
  if (entry == NULL)
    {
      g_autofree char *message = g_strdup_printf ("no installed app has the ID '%s'", app_id);
      g_dbus_method_invocation_return_dbus_error (invocation, CORE_ERROR "NoSuchApp", message);
    }
  return entry;
}

static void
list_apps (CoreService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  g_dbus_method_invocation_return_value (invocation, g_variant_new ("(@aa{sv})", shown_apps (service, TRUE)));
}

static void
get_app (CoreService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  const char *app_id;
  g_variant_get (parameters, "(&s)", &app_id);
  CoreDesktopEntry *entry = find (service, app_id, invocation);
  if (entry != NULL)
    g_dbus_method_invocation_return_value (invocation, g_variant_new ("(@a{sv})", describe (service, entry, TRUE)));
}

typedef struct {
  GDBusMethodInvocation *invocation;
  CoreDesktopEntry *entry;
} LaunchRequest;

static void
launched (guint32 pid, const char *error, gpointer data)
{
  LaunchRequest *request = data;
  if (error != NULL)
    {
      const char *name = *request->entry->name != '\0' ? request->entry->name : request->entry->id;
      g_autofree char *message = g_strdup_printf ("%s: %s", name, error);
      g_dbus_method_invocation_return_dbus_error (request->invocation, CORE_ERROR "LaunchFailed", message);
    }
  else
    g_dbus_method_invocation_return_value (request->invocation, g_variant_new ("(u)", pid));
  core_desktop_entry_unref (request->entry);
  g_free (request);
}

static void
start (CoreService *service, const char *app_id, const char * const *uris, const char * const *environment,
       GDBusMethodInvocation *invocation)
{
  CoreDesktopEntry *entry = find (service, app_id, invocation);
  if (entry == NULL)
    return;
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) commands = core_commands (entry, uris, &error);
  if (commands == NULL)
    {
      gboolean invalid = g_error_matches (error, CORE_DESKTOP_ERROR, CORE_DESKTOP_ERROR_INVALID_URI);
      g_dbus_method_invocation_return_dbus_error (invocation, invalid ? INVALID_ARGS : CORE_ERROR "LaunchFailed",
                                                  error->message);
      return;
    }
  LaunchRequest *request = g_new0 (LaunchRequest, 1);
  request->invocation = invocation;
  request->entry = core_desktop_entry_ref (entry);
  g_autofree char *directory = core_working_directory (entry, NULL);
  core_launcher_launch (service->launcher, entry, commands, directory, environment, launched, request);
}

static void
launch (CoreService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  const char *app_id;
  g_variant_get (parameters, "(&s)", &app_id);
  start (service, app_id, NULL, NULL, invocation);
}

static void
launch_uris (CoreService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  const char *app_id;
  g_autofree const char **uris = NULL;
  g_autoptr (GVariant) options = NULL;
  g_variant_get (parameters, "(&s^a&s@a{sv})", &app_id, &uris, &options);
  g_autoptr (GVariant) token = g_variant_lookup_value (options, "activation-token", NULL);
  g_auto (GStrv) environment = NULL;
  if (token != NULL)
    {
      if (!g_variant_is_of_type (token, G_VARIANT_TYPE_STRING))
        {
          g_dbus_method_invocation_return_dbus_error (invocation, INVALID_ARGS,
                                                      "the option activation-token is a string");
          return;
        }
      const char *text = g_variant_get_string (token, NULL);
      if (*text != '\0')
        {
          environment = g_new0 (char *, 3);
          environment[0] = g_strconcat ("XDG_ACTIVATION_TOKEN=", text, NULL);
          environment[1] = g_strconcat ("DESKTOP_STARTUP_ID=", text, NULL);
        }
    }
  /* Other options are for later versions: ignored. */
  start (service, app_id, uris, (const char * const *) environment, invocation);
}

static GVariant *
running_property (CoreService *service)
{
  return g_variant_new_strv ((const char * const *) service->running, -1);
}

static void
update_running (gpointer data)
{
  CoreService *service = data;
  g_auto (GStrv) running = core_launcher_running (service->launcher, service->known);
  if (g_strv_equal ((const char * const *) running, (const char * const *) service->running))
    return;
  g_strfreev (service->running);
  service->running = g_steal_pointer (&running);
  if (g_log_get_debug_enabled ())
    {
      g_autofree char *list = g_strjoinv (" ", service->running);
      g_debug ("running: %s", *list != '\0' ? list : "none");
    }
  GVariantBuilder changed;
  g_variant_builder_init (&changed, G_VARIANT_TYPE_VARDICT);
  g_variant_builder_add (&changed, "{sv}", "Running", running_property (service));
  emit (service, PROPERTIES, "PropertiesChanged", g_variant_new ("(sa{sv}as)", CORE_APPS, &changed, NULL));
}

static void watch_apps (CoreService *service);

static int
compare_strings (const void *a, const void *b)
{
  return strcmp (*(char * const *) a, *(char * const *) b);
}

/* What List and Get answer, but for which apps run. */
static GVariant *
catalogue (CoreService *service)
{
  guint count = 0;
  g_autofree char **known = (char **) g_hash_table_get_keys_as_array (service->known, &count);
  qsort (known, count, sizeof (char *), compare_strings);
  return g_variant_ref_sink (g_variant_new ("(^as@aa{sv})", known, shown_apps (service, FALSE)));
}

static gboolean
rescan (gpointer data)
{
  CoreService *service = data;
  service->rescan = 0;
  g_autoptr (GVariant) before = catalogue (service);
  core_apps_scan (service->apps);
  g_hash_table_unref (service->known);
  service->known = core_apps_known (service->apps);
  watch_apps (service);
  g_autoptr (GVariant) after = catalogue (service);
  if (!g_variant_equal (before, after))
    {
      g_autoptr (GVariant) shown = g_variant_get_child_value (after, 1);
      g_info ("apps changed: %zu shown, %u installed", g_variant_n_children (shown),
              g_hash_table_size (service->known));
      emit (service, CORE_APPS, "AppsChanged", NULL);
    }
  update_running (service);
  return G_SOURCE_REMOVE;
}

/* A local file: the service needs no other kind, and GIO's local one does
 * not load GVfs and its daemon. */
static GFile *
local_file (const char *path)
{
  return g_vfs_get_file_for_path (g_vfs_get_local (), path);
}

static gboolean
ignored (GFileMonitorEvent event)
{
  return event == G_FILE_MONITOR_EVENT_ATTRIBUTE_CHANGED || event == G_FILE_MONITOR_EVENT_PRE_UNMOUNT;
}

static void
apps_folder_changed (GFileMonitor *monitor, GFile *file, GFile *other, GFileMonitorEvent event, gpointer data)
{
  CoreService *service = data;
  if (ignored (event))
    return;
  g_clear_handle_id (&service->rescan, g_source_remove);
  service->rescan = g_timeout_add (RESCAN_DELAY_MS, rescan, service);
}

static void
cancel_monitors (GPtrArray *monitors, gpointer service)
{
  for (guint i = 0; i < monitors->len; i++)
    {
      GFileMonitor *monitor = g_ptr_array_index (monitors, i);
      g_signal_handlers_disconnect_by_data (monitor, service);
      g_file_monitor_cancel (monitor);
    }
  g_ptr_array_set_size (monitors, 0);
}

static void
watch_apps (CoreService *service)
{
  cancel_monitors (service->app_monitors, service);
  g_auto (GStrv) folders = core_apps_watched_dirs (service->apps);
  for (char **folder = folders; *folder != NULL; folder++)
    {
      g_autoptr (GFile) file = local_file (*folder);
      g_autoptr (GError) error = NULL;
      GFileMonitor *monitor = g_file_monitor_directory (file, G_FILE_MONITOR_WATCH_MOVES, NULL, &error);
      if (monitor == NULL)
        {
          g_warning ("cannot watch %s: %s", *folder, error->message);
          continue;
        }
      g_signal_connect (monitor, "changed", G_CALLBACK (apps_folder_changed), service);
      g_ptr_array_add (service->app_monitors, monitor);
    }
}

/* Settings ------------------------------------------------------------------------ */

static void
get_setting (CoreService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  const char *key;
  g_variant_get (parameters, "(&s)", &key);
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) value = core_settings_get (service->settings, key, &error);
  if (value == NULL)
    return_setting_error (invocation, error);
  else
    g_dbus_method_invocation_return_value (invocation, g_variant_new ("(v)", value));
}

static void
set_setting (CoreService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  const char *key;
  g_autoptr (GVariant) value = NULL;
  g_variant_get (parameters, "(&sv)", &key, &value);
  g_autoptr (GError) error = NULL;
  if (core_settings_set (service->settings, key, value, &error))
    g_dbus_method_invocation_return_value (invocation, NULL);
  else
    return_setting_error (invocation, error);
}

static void
reset_setting (CoreService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  const char *key;
  g_variant_get (parameters, "(&s)", &key);
  g_autoptr (GError) error = NULL;
  if (core_settings_reset (service->settings, key, &error))
    g_dbus_method_invocation_return_value (invocation, NULL);
  else
    return_setting_error (invocation, error);
}

static void
list_settings (CoreService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  g_dbus_method_invocation_return_value (invocation,
                                         g_variant_new ("(@a{sv})", core_settings_values (service->settings)));
}

static void
settings_changed (GVariant *values, const char * const *removed, gpointer data)
{
  emit (data, CORE_SETTINGS, "Changed", g_variant_new ("(@a{sv}^as)", values, removed));
}

static gboolean
reload_settings (gpointer data)
{
  CoreService *service = data;
  service->reload = 0;
  core_settings_reload (service->settings);
  return G_SOURCE_REMOVE;
}

static void
settings_file_changed (GFileMonitor *monitor, GFile *file, GFile *other, GFileMonitorEvent event, gpointer data)
{
  CoreService *service = data;
  if (ignored (event))
    return;
  g_clear_handle_id (&service->reload, g_source_remove);
  service->reload = g_timeout_add (SETTINGS_DELAY_MS, reload_settings, service);
}

static void
watch_settings (CoreService *service)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (GFile) file = local_file (service->settings->path);
  GFileMonitor *monitor = g_file_monitor_file (file, G_FILE_MONITOR_WATCH_MOVES, NULL, &error);
  if (monitor != NULL)
    g_ptr_array_add (service->settings_monitors, monitor);
  else
    g_warning ("cannot watch %s: %s", service->settings->path, error->message);
  for (char **folder = service->settings->dirs; *folder != NULL; folder++)
    {
      g_autoptr (GFile) dir = local_file (*folder);
      g_clear_error (&error);
      monitor = g_file_monitor_directory (dir, G_FILE_MONITOR_WATCH_MOVES, NULL, &error);
      if (monitor != NULL)
        g_ptr_array_add (service->settings_monitors, monitor);
      else
        g_warning ("cannot watch %s: %s", *folder, error->message);
    }
  for (guint i = 0; i < service->settings_monitors->len; i++)
    g_signal_connect (g_ptr_array_index (service->settings_monitors, i), "changed",
                      G_CALLBACK (settings_file_changed), service);
}

/* D-Bus ------------------------------------------------------------------------------ */

typedef void (*Handler) (CoreService *service, GVariant *parameters, GDBusMethodInvocation *invocation);

static const struct {
  const char *interface;
  const char *name;
  Handler handler;
} METHODS[] = {
  { CORE_APPS, "List", list_apps },
  { CORE_APPS, "Get", get_app },
  { CORE_APPS, "Launch", launch },
  { CORE_APPS, "LaunchUris", launch_uris },
  { CORE_SETTINGS, "Get", get_setting },
  { CORE_SETTINGS, "Set", set_setting },
  { CORE_SETTINGS, "Reset", reset_setting },
  { CORE_SETTINGS, "List", list_settings },
};

static const struct {
  const char *interface;
  const char *name;
  GVariant *(*get) (CoreService *service);
} PROPERTIES_HANDLED[] = {
  { CORE_APPS, "Running", running_property },
};

GStrv
core_service_methods (void)
{
  g_autoptr (GStrvBuilder) names = g_strv_builder_new ();
  for (guint i = 0; i < G_N_ELEMENTS (METHODS); i++)
    g_strv_builder_take (names, g_strdup_printf ("%s.%s", METHODS[i].interface, METHODS[i].name));
  return g_strv_builder_end (names);
}

GStrv
core_service_properties (void)
{
  g_autoptr (GStrvBuilder) names = g_strv_builder_new ();
  for (guint i = 0; i < G_N_ELEMENTS (PROPERTIES_HANDLED); i++)
    g_strv_builder_take (names, g_strdup_printf ("%s.%s", PROPERTIES_HANDLED[i].interface,
                                                 PROPERTIES_HANDLED[i].name));
  return g_strv_builder_end (names);
}

static void
method_call (GDBusConnection *bus, const char *sender, const char *path, const char *interface,
             const char *method, GVariant *parameters, GDBusMethodInvocation *invocation, gpointer data)
{
  for (guint i = 0; i < G_N_ELEMENTS (METHODS); i++)
    if (g_str_equal (METHODS[i].interface, interface) && g_str_equal (METHODS[i].name, method))
      {
        METHODS[i].handler (data, parameters, invocation);
        return;
      }
  g_autofree char *message = g_strdup_printf ("no method %s", method);
  g_dbus_method_invocation_return_dbus_error (invocation, "org.freedesktop.DBus.Error.UnknownMethod", message);
}

static GVariant *
get_property (GDBusConnection *bus, const char *sender, const char *path, const char *interface,
              const char *name, GError **error, gpointer data)
{
  for (guint i = 0; i < G_N_ELEMENTS (PROPERTIES_HANDLED); i++)
    if (g_str_equal (PROPERTIES_HANDLED[i].interface, interface) && g_str_equal (PROPERTIES_HANDLED[i].name, name))
      return PROPERTIES_HANDLED[i].get (data);
  g_set_error (error, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_PROPERTY, "no property %s", name);
  return NULL;
}

static const GDBusInterfaceVTable VTABLE = { method_call, get_property, NULL, { 0 } };

/* The service ----------------------------------------------------------------------- */

CoreService *
core_service_new (GDBusConnection *bus, const char * const *envp, GError **error)
{
  g_autoptr (CoreService) service = g_new0 (CoreService, 1);
  service->bus = g_object_ref (bus);
  service->app_monitors = g_ptr_array_new_with_free_func (g_object_unref);
  service->settings_monitors = g_ptr_array_new_with_free_func (g_object_unref);
  for (guint i = 0; i < G_N_ELEMENTS (INTERFACES); i++)
    if ((service->infos[i] = core_interface_info (INTERFACES[i], error)) == NULL)
      return NULL;
  /* The XML files are the interface: the handlers must match them. */
  g_auto (GStrv) methods = core_service_methods ();
  g_auto (GStrv) properties = core_service_properties ();
  if (!core_check_handlers (service->infos, (const char * const *) methods, (const char * const *) properties,
                            error))
    return NULL;

  service->apps = core_apps_new (envp);
  service->known = core_apps_known (service->apps);
  service->running = g_new0 (char *, 1);
  service->launcher = core_launcher_new (bus, update_running, service);
  g_strfreev (service->running);
  service->running = core_launcher_running (service->launcher, service->known);
  g_autofree char *path = core_settings_user_file (envp);
  g_auto (GStrv) dirs = core_settings_default_dirs (envp);
  service->settings = core_settings_new (path, (const char * const *) dirs, settings_changed, service);
  watch_apps (service);
  watch_settings (service);
  for (guint i = 0; i < G_N_ELEMENTS (INTERFACES); i++)
    {
      service->registrations[i] = g_dbus_connection_register_object (bus, CORE_OBJECT_PATH, service->infos[i],
                                                                     &VTABLE, service, NULL, error);
      if (service->registrations[i] == 0)
        return NULL;
    }
  return g_steal_pointer (&service);
}

void
core_service_free (CoreService *service)
{
  for (guint i = 0; i < G_N_ELEMENTS (service->registrations); i++)
    if (service->registrations[i] != 0)
      g_dbus_connection_unregister_object (service->bus, service->registrations[i]);
  g_clear_handle_id (&service->rescan, g_source_remove);
  g_clear_handle_id (&service->reload, g_source_remove);
  if (service->app_monitors != NULL)
    {
      cancel_monitors (service->app_monitors, service);
      g_ptr_array_unref (service->app_monitors);
    }
  if (service->settings_monitors != NULL)
    {
      cancel_monitors (service->settings_monitors, service);
      g_ptr_array_unref (service->settings_monitors);
    }
  g_clear_pointer (&service->launcher, core_launcher_free);
  g_clear_pointer (&service->settings, core_settings_free);
  g_clear_pointer (&service->known, g_hash_table_unref);
  g_clear_pointer (&service->apps, core_apps_free);
  g_strfreev (service->running);
  for (guint i = 0; service->infos[i] != NULL; i++)
    g_dbus_interface_info_unref (service->infos[i]);
  g_object_unref (service->bus);
  g_free (service);
}

char *
core_service_summary (CoreService *service)
{
  g_autoptr (GVariant) settings = g_variant_ref_sink (core_settings_values (service->settings));
  return g_strdup_printf ("%u apps, %u running, %zu settings (%s)", g_hash_table_size (service->known),
                          g_strv_length (service->running), g_variant_n_children (settings),
                          core_launcher_uses_systemd (service->launcher) ? "starting apps as systemd services"
                                                                         : "starting apps directly");
}
