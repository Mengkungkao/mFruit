#include "service.h"

#include "authority.h"
#include "clock.h"
#include "firmware.h"
#include "keyring.h"
#include "packages.h"
#include "passcode.h"
#include "people.h"
#include "resources.h"
#include "restart.h"
#include "settings.h"
#include "timezone.h"

#include <string.h>

#define PROPERTIES "org.freedesktop.DBus.Properties"

struct SystemService {
  GDBusConnection *bus;
  SystemConfig *config;
  SystemRestart *restart;
  GDBusInterfaceInfo *infos[6];  /* NULL-ended */
  guint registrations[5];
  GMutex changing;               /* one change at a time */
  GMutex renewing;               /* one password at a time */
  guint busy;                    /* calls not yet answered */
  guint idle_seconds;
  guint idle;
  GSourceFunc on_idle;
  gpointer on_idle_data;
};

static const char *const INTERFACES[] = { SYSTEM_SETTINGS, SYSTEM_POWER, SYSTEM_STORAGE, SYSTEM_PASSCODE,
                                           SYSTEM_PEOPLE };

/* The interfaces ---------------------------------------------------------------- */

GDBusInterfaceInfo *
system_interface_from_xml (const char *xml, const char *name, GError **error)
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
system_interface_info (const char *name, GError **error)
{
  g_autofree char *path = g_strdup_printf ("/org/mfruitos/system/%s.xml", name);
  g_autoptr (GBytes) xml = g_resource_lookup_data (system_get_resource (), path, G_RESOURCE_LOOKUP_FLAGS_NONE,
                                                   error);
  if (xml == NULL)
    return NULL;
  /* Resource data ends with a NUL. */
  return system_interface_from_xml (g_bytes_get_data (xml, NULL), name, error);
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
system_check_handlers (GDBusInterfaceInfo * const *infos, const char * const *methods,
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

/* Calls: each counts until it is answered; with none, the service may end. */

static gboolean
idle_reached (gpointer data)
{
  SystemService *service = data;
  service->idle = 0;
  return service->on_idle (service->on_idle_data);
}

static void
begin (SystemService *service)
{
  service->busy++;
  g_clear_handle_id (&service->idle, g_source_remove);
}

static void
end (SystemService *service)
{
  if (--service->busy == 0 && service->idle_seconds > 0 && service->on_idle != NULL)
    service->idle = g_timeout_add_seconds (service->idle_seconds, idle_reached, service);
}

static void
reply (SystemService *service, GDBusMethodInvocation *invocation, GVariant *value)
{
  g_dbus_method_invocation_return_value (invocation, value);
  end (service);
}

static void
reply_error (SystemService *service, GDBusMethodInvocation *invocation, const GError *error)
{
  g_dbus_method_invocation_return_dbus_error (invocation, system_error_dbus_name (error), error->message);
  end (service);
}

static void
emit (SystemService *service, const char *interface, const char *signal, GVariant *parameters)
{
  g_autoptr (GError) error = NULL;
  if (!g_dbus_connection_emit_signal (service->bus, NULL, SYSTEM_OBJECT_PATH, interface, signal, parameters,
                                      &error))
    g_warning ("cannot send %s.%s: %s", interface, signal, error->message);
}

typedef struct Gathering Gathering;

typedef struct {
  SystemService *service;
  GDBusMethodInvocation *invocation;
  Gathering *gathering;
  const SystemSetting *setting;
  GVariant *value;
  SystemCaller *caller;
  GVariant *before;
  GVariant *after;
  const char *method;
  gint64 time;                   /* SetTime's, and when it was called */
  gint64 called;
  char *secret;                  /* a passcode or a password */
  char *password;                /* the password, beside a new passcode */
  SystemPeopleChange *people;
} Call;

static Call *
call_new (SystemService *service, GDBusMethodInvocation *invocation)
{
  Call *call = g_new0 (Call, 1);
  call->service = service;
  call->invocation = invocation;
  return call;
}

static void
call_free (Call *call)
{
  g_clear_pointer (&call->value, g_variant_unref);
  g_clear_pointer (&call->caller, system_caller_free);
  g_clear_pointer (&call->before, g_variant_unref);
  g_clear_pointer (&call->after, g_variant_unref);
  /* They overwrite a secret first. */
  system_keys_free (call->secret);
  system_keys_free (call->password);
  g_clear_pointer (&call->people, system_people_change_free);
  g_free (call);
}

static const SystemSetting *
find_setting (const char *name, GError **error)
{
  const SystemSetting *setting = system_setting_find (name);
  if (setting == NULL)
    g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_INVALID, "no setting named '%s'", name);
  return setting;
}

static const char *
who (const SystemCaller *caller)
{
  return caller->user != NULL ? caller->user : caller->uid == 0 ? "root" : "an unknown user";
}

/* Settings: reading ------------------------------------------------------------- */

static void
read_thread (GTask *task, gpointer source, gpointer data, GCancellable *cancellable)
{
  Call *call = data;
  GError *error = NULL;
  GVariant *value = system_setting_read (call->service->config, call->setting, &error);
  if (value != NULL)
    g_task_return_pointer (task, value, (GDestroyNotify) g_variant_unref);
  else
    g_task_return_error (task, error);
}

static void
run_read (Call *call, GAsyncReadyCallback done)
{
  GTask *task = g_task_new (NULL, NULL, done, call);
  g_task_set_task_data (task, call, NULL);
  g_task_run_in_thread (task, read_thread);
  g_object_unref (task);
}

static void
got_setting (GObject *source, GAsyncResult *result, gpointer data)
{
  Call *call = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) value = g_task_propagate_pointer (G_TASK (result), &error);
  if (value != NULL)
    reply (call->service, call->invocation, g_variant_new ("(v)", value));
  else
    reply_error (call->service, call->invocation, error);
  call_free (call);
}

static void
get_setting (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  const char *name;
  g_variant_get (parameters, "(&s)", &name);
  g_autoptr (GError) error = NULL;
  const SystemSetting *setting = find_setting (name, &error);
  if (setting == NULL)
    {
      reply_error (service, invocation, error);
      return;
    }
  Call *call = call_new (service, invocation);
  call->setting = setting;
  run_read (call, got_setting);
}

/* GetAll reads every setting at once: raspi-config takes a moment for each. */
struct Gathering {
  SystemService *service;
  GDBusMethodInvocation *invocation;
  GVariantDict values;
  GHashTable *errors;
  guint pending;
};

static void
got_one (GObject *source, GAsyncResult *result, gpointer data)
{
  Call *call = data;
  Gathering *gathering = call->gathering;
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) value = g_task_propagate_pointer (G_TASK (result), &error);
  if (value != NULL)
    g_variant_dict_insert_value (&gathering->values, call->setting->name, value);
  else
    g_hash_table_insert (gathering->errors, (char *) call->setting->name, g_strdup (error->message));
  call_free (call);
  if (--gathering->pending > 0)
    return;

  GVariantBuilder errors;
  g_variant_builder_init (&errors, G_VARIANT_TYPE ("a{ss}"));
  GHashTableIter iter;
  gpointer name, message;
  g_hash_table_iter_init (&iter, gathering->errors);
  while (g_hash_table_iter_next (&iter, &name, &message))
    g_variant_builder_add (&errors, "{ss}", name, message);
  reply (gathering->service, gathering->invocation,
         g_variant_new ("(@a{sv}a{ss})", g_variant_dict_end (&gathering->values), &errors));
  g_hash_table_unref (gathering->errors);
  g_free (gathering);
}

static void
get_all (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  Gathering *gathering = g_new0 (Gathering, 1);
  gathering->service = service;
  gathering->invocation = invocation;
  g_variant_dict_init (&gathering->values, NULL);
  gathering->errors = g_hash_table_new_full (g_str_hash, g_str_equal, NULL, g_free);
  gsize n;
  const SystemSetting *settings = system_settings (&n);
  gathering->pending = n;
  for (gsize i = 0; i < n; i++)
    {
      Call *call = call_new (service, NULL);
      call->gathering = gathering;
      call->setting = &settings[i];
      run_read (call, got_one);
    }
}

static void
list_timezones (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  g_autoptr (GError) error = NULL;
  g_auto (GStrv) zones = system_timezones (service->config, &error);
  if (zones == NULL)
    {
      g_autoptr (GError) failed = g_error_new (SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "cannot read the time zones: %s",
                                               error->message);
      reply_error (service, invocation, failed);
      return;
    }
  reply (service, invocation, g_variant_new ("(^as)", zones));
}

/* Settings: changing ------------------------------------------------------------- */

static GVariant *
restart_needed (SystemService *service)
{
  g_auto (GStrv) names = system_restart_names (service->restart);
  return g_variant_new_strv ((const char * const *) names, -1);
}

static void
write_thread (GTask *task, gpointer source, gpointer data, GCancellable *cancellable)
{
  Call *call = data;
  GError *error = NULL;
  g_mutex_lock (&call->service->changing);
  gboolean done = system_setting_write (call->service->config, call->caller, call->setting, call->value,
                                        &call->before, &call->after, &error);
  g_mutex_unlock (&call->service->changing);
  if (done)
    g_task_return_boolean (task, TRUE);
  else
    g_task_return_error (task, error);
}

static void
written (GObject *source, GAsyncResult *result, gpointer data)
{
  Call *call = data;
  SystemService *service = call->service;
  const SystemSetting *setting = call->setting;
  g_autoptr (GError) error = NULL;
  if (!g_task_propagate_boolean (G_TASK (result), &error))
    {
      g_warning ("cannot change %s, as %s asked: %s", setting->name, who (call->caller), error->message);
      reply_error (service, call->invocation, error);
      call_free (call);
      return;
    }

  if (!g_variant_equal (call->before, call->after))
    {
      g_autofree char *before = system_setting_show (call->before);
      g_autofree char *after = system_setting_show (call->after);
      g_message ("%s: %s -> %s, as %s asked", setting->name, before, after, who (call->caller));
    }
  if (setting->restart && system_restart_note (service->restart, setting->name, call->before, call->after))
    {
      GVariantBuilder changed;
      g_variant_builder_init (&changed, G_VARIANT_TYPE_VARDICT);
      g_variant_builder_add (&changed, "{sv}", "RestartNeeded", restart_needed (service));
      emit (service, PROPERTIES, "PropertiesChanged",
            g_variant_new ("(sa{sv}^as)", SYSTEM_POWER, &changed, (const char * const[]) { NULL }));
    }
  if (!g_variant_equal (call->before, call->after))
    {
      GVariantBuilder values;
      g_variant_builder_init (&values, G_VARIANT_TYPE_VARDICT);
      g_variant_builder_add (&values, "{sv}", setting->name, call->after);
      emit (service, SYSTEM_SETTINGS, "Changed", g_variant_new ("(a{sv})", &values));
    }
  reply (service, call->invocation, g_variant_new ("(b)", system_restart_needs (service->restart, setting->name)));
  call_free (call);
}

static void
authorized_to_set (GObject *source, GAsyncResult *result, gpointer data)
{
  Call *call = data;
  g_autoptr (GError) error = NULL;
  call->caller = system_authorize_finish (result, &error);
  if (call->caller == NULL)
    {
      g_info ("not changing %s: %s", call->setting->name, error->message);
      reply_error (call->service, call->invocation, error);
      call_free (call);
      return;
    }
  GTask *task = g_task_new (NULL, NULL, written, call);
  g_task_set_task_data (task, call, NULL);
  g_task_run_in_thread (task, write_thread);
  g_object_unref (task);
}

static void
set_setting (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  const char *name;
  g_autoptr (GVariant) value = NULL;
  g_variant_get (parameters, "(&sv)", &name, &value);
  g_autoptr (GError) error = NULL;
  const SystemSetting *setting = find_setting (name, &error);
  /* The value is checked before anyone is asked for a password. */
  g_autoptr (GVariant) checked = setting != NULL ? system_setting_check (service->config, setting, value, &error)
                                                 : NULL;
  if (checked == NULL)
    {
      reply_error (service, invocation, error);
      return;
    }
  Call *call = call_new (service, invocation);
  call->setting = setting;
  call->value = g_steal_pointer (&checked);
  system_authorize_async (service->bus, invocation, setting->action, authorized_to_set, call);
}

/* Settings: the time ------------------------------------------------------------ */

static void
timedated_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  Call *call = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) answer = g_dbus_connection_call_finish (G_DBUS_CONNECTION (source), result, &error);
  if (answer != NULL)
    {
      g_autoptr (GDateTime) time = g_date_time_new_from_unix_utc_usec (call->time);
      g_autofree char *shown = g_date_time_format_iso8601 (time);
      g_message ("the clock: %s, as %s asked", shown, who (call->caller));
      reply (call->service, call->invocation, NULL);
    }
  else
    {
      g_autoptr (GError) refused = system_clock_refused (error);
      g_warning ("cannot set the clock, as %s asked: %s", who (call->caller), refused->message);
      reply_error (call->service, call->invocation, refused);
    }
  call_free (call);
}

static void
authorized_to_set_time (GObject *source, GAsyncResult *result, gpointer data)
{
  Call *call = data;
  g_autoptr (GError) error = NULL;
  call->caller = system_authorize_finish (result, &error);
  if (call->caller == NULL)
    {
      g_info ("not setting the clock: %s", error->message);
      reply_error (call->service, call->invocation, error);
      call_free (call);
      return;
    }
  /* The time was right when it was asked for: typing a password took some. */
  call->time += g_get_monotonic_time () - call->called;
  g_dbus_connection_call (call->service->bus, SYSTEM_TIMEDATED, SYSTEM_TIMEDATED_PATH, SYSTEM_TIMEDATED, "SetTime",
                          g_variant_new ("(xbb)", call->time, FALSE, FALSE), NULL, G_DBUS_CALL_FLAGS_NONE, -1, NULL,
                          timedated_answered, call);
}

static void
set_time (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  gint64 time;
  g_variant_get (parameters, "(x)", &time);
  if (!system_clock_time_valid (time))
    {
      g_autoptr (GError) error = g_error_new_literal (SYSTEM_ERROR, SYSTEM_ERROR_INVALID,
                                                      "the time must be from 2000 to 2099");
      reply_error (service, invocation, error);
      return;
    }
  Call *call = call_new (service, invocation);
  call->time = time;
  call->called = g_get_monotonic_time ();
  system_authorize_async (service->bus, invocation, SYSTEM_ACTION "set-time", authorized_to_set_time, call);
}

/* Power ------------------------------------------------------------------------------- */

static void
logind_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  Call *call = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) answer = g_dbus_connection_call_finish (G_DBUS_CONNECTION (source), result, &error);
  if (answer != NULL)
    reply (call->service, call->invocation, NULL);
  else
    {
      g_dbus_error_strip_remote_error (error);
      g_autoptr (GError) failed = g_error_new (SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "systemd-logind refused: %s",
                                               error->message);
      g_warning ("%s, as %s asked: %s", call->method, who (call->caller), failed->message);
      reply_error (call->service, call->invocation, failed);
    }
  call_free (call);
}

static void
authorized_power (GObject *source, GAsyncResult *result, gpointer data)
{
  Call *call = data;
  g_autoptr (GError) error = NULL;
  call->caller = system_authorize_finish (result, &error);
  if (call->caller == NULL)
    {
      g_info ("not doing %s: %s", call->method, error->message);
      reply_error (call->service, call->invocation, error);
      call_free (call);
      return;
    }
  g_message ("%s, as %s asked", g_str_equal (call->method, "Reboot") ? "restarting" : "shutting down",
             who (call->caller));
  /* As root, which logind allows; not interactive: polkit has decided. */
  g_dbus_connection_call (call->service->bus, "org.freedesktop.login1", "/org/freedesktop/login1",
                          "org.freedesktop.login1.Manager", call->method, g_variant_new ("(b)", FALSE), NULL,
                          G_DBUS_CALL_FLAGS_NONE, -1, NULL, logind_answered, call);
}

static void
power (SystemService *service, GDBusMethodInvocation *invocation, const char *method)
{
  Call *call = call_new (service, invocation);
  call->method = method;
  system_authorize_async (service->bus, invocation, SYSTEM_ACTION "power", authorized_power, call);
}

static void
reboot (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  power (service, invocation, "Reboot");
}

static void
power_off (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  power (service, invocation, "PowerOff");
}

static void
throttled_thread (GTask *task, gpointer source, gpointer data, GCancellable *cancellable)
{
  Call *call = data;
  GError *error = NULL;
  guint32 flags;
  if (system_firmware_throttled (call->service->config, &flags, &error))
    g_task_return_int (task, flags);
  else
    g_task_return_error (task, error);
}

static void
got_throttled (GObject *source, GAsyncResult *result, gpointer data)
{
  Call *call = data;
  g_autoptr (GError) error = NULL;
  gssize flags = g_task_propagate_int (G_TASK (result), &error);
  if (error == NULL)
    reply (call->service, call->invocation, g_variant_new ("(u)", (guint32) flags));
  else
    reply_error (call->service, call->invocation, error);
  call_free (call);
}

/* It only reads, so polkit is not asked. */
static void
get_throttled (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  Call *call = call_new (service, invocation);
  GTask *task = g_task_new (NULL, NULL, got_throttled, call);
  g_task_set_task_data (task, call, NULL);
  g_task_run_in_thread (task, throttled_thread);
  g_object_unref (task);
}

/* Storage ----------------------------------------------------------------------------- */

static void
clear_thread (GTask *task, gpointer source, gpointer data, GCancellable *cancellable)
{
  Call *call = data;
  GError *error = NULL;
  /* A change may be installing a package. */
  g_mutex_lock (&call->service->changing);
  gboolean done = system_packages_clear (call->service->config, &error);
  g_mutex_unlock (&call->service->changing);
  if (done)
    g_task_return_boolean (task, TRUE);
  else
    g_task_return_error (task, error);
}

static void
cleared (GObject *source, GAsyncResult *result, gpointer data)
{
  Call *call = data;
  g_autoptr (GError) error = NULL;
  if (g_task_propagate_boolean (G_TASK (result), &error))
    {
      g_message ("cleared the downloaded packages, as %s asked", who (call->caller));
      reply (call->service, call->invocation, NULL);
    }
  else
    {
      g_warning ("cannot clear the downloaded packages, as %s asked: %s", who (call->caller), error->message);
      reply_error (call->service, call->invocation, error);
    }
  call_free (call);
}

static void
authorized_to_clear (GObject *source, GAsyncResult *result, gpointer data)
{
  Call *call = data;
  g_autoptr (GError) error = NULL;
  call->caller = system_authorize_finish (result, &error);
  if (call->caller == NULL)
    {
      g_info ("not clearing the downloaded packages: %s", error->message);
      reply_error (call->service, call->invocation, error);
      call_free (call);
      return;
    }
  GTask *task = g_task_new (NULL, NULL, cleared, call);
  g_task_set_task_data (task, call, NULL);
  g_task_run_in_thread (task, clear_thread);
  g_object_unref (task);
}

static void
clear_packages (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  Call *call = call_new (service, invocation);
  system_authorize_async (service->bus, invocation, SYSTEM_ACTION "clear-packages", authorized_to_clear, call);
}

/* Passcode ---------------------------------------------------------------------------- */

/* What to do in a worker thread, once it is known who called and, where an
 * action is given, that they may. method is the name for the log. */
static void
passcode_call (SystemService *service, GDBusMethodInvocation *invocation, const char *method, const char *secret,
               const char *action, GAsyncReadyCallback next)
{
  Call *call = call_new (service, invocation);
  call->method = method;
  call->secret = g_strdup (secret);
  system_authorize_async (service->bus, invocation, action, next, call);
}

/* Who it is, and not root; the call is answered when it is nobody. */
static gboolean
passcode_caller (Call *call, GAsyncResult *result)
{
  g_autoptr (GError) error = NULL;
  call->caller = system_authorize_finish (result, &error);
  if (call->caller != NULL && call->caller->user == NULL)
    g_set_error_literal (&error, SYSTEM_ERROR, SYSTEM_ERROR_INVALID, "only a person who logs in has a passcode");
  if (error == NULL)
    return TRUE;
  g_info ("passcode, %s: %s", call->method, error->message);
  reply_error (call->service, call->invocation, error);
  call_free (call);
  return FALSE;
}

static void
work_on (Call *call, GTaskThreadFunc work, GAsyncReadyCallback done)
{
  GTask *task = g_task_new (NULL, NULL, done, call);
  g_task_set_task_data (task, call, NULL);
  g_task_run_in_thread (task, work);
  g_object_unref (task);
}

/* The wrong tries, as they are now. */
static SystemTries
tries_now (const Call *call)
{
  SystemTries tries;
  system_tries_init (&tries, call->service->config->passcodes, call->service->config->passcode_memory);
  return tries;
}

static void
check_passcode_thread (GTask *task, gpointer source, gpointer data, GCancellable *cancellable)
{
  Call *call = data;
  GError *error = NULL;
  SystemPasscodeAnswer answer;
  const SystemTries tries = tries_now (call);
  if (system_passcode_check (&tries, call->caller->user, call->caller->uid, call->secret, &answer, &error))
    {
      if (answer == SYSTEM_PASSCODE_RIGHT)
        system_keys_seen (&tries, call->caller->user, call->caller->uid, SYSTEM_TRIES_PASSCODE, call->secret);
      g_task_return_int (task, answer);
    }
  else
    g_task_return_error (task, error);
}

static void
checked_passcode (GObject *source, GAsyncResult *result, gpointer data)
{
  Call *call = data;
  g_autoptr (GError) error = NULL;
  SystemPasscodeAnswer answer = (SystemPasscodeAnswer) g_task_propagate_int (G_TASK (result), &error);
  if (error != NULL)
    {
      g_warning ("cannot check the passcode of %s: %s", who (call->caller), error->message);
      reply_error (call->service, call->invocation, error);
    }
  else
    {
      static const struct {
        const char *says;
        const char *logs;
      } answers[] = {
        [SYSTEM_PASSCODE_RIGHT] = { "right", NULL },
        [SYSTEM_PASSCODE_WRONG] = { "wrong", "a wrong one" },
        [SYSTEM_PASSCODE_WAITS] = { "wait", "it has to wait" },
        [SYSTEM_PASSCODE_NEEDS_PASSWORD] = { "password", "the password is needed" },
      };
      if (answers[answer].logs != NULL)
        g_message ("the passcode of %s: %s", who (call->caller), answers[answer].logs);
      reply (call->service, call->invocation, g_variant_new ("(s)", answers[answer].says));
    }
  call_free (call);
}

static void
know_who_checks (GObject *source, GAsyncResult *result, gpointer data)
{
  if (passcode_caller (data, result))
    work_on (data, check_passcode_thread, checked_passcode);
}

static void
check_passcode (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  const char *code;
  g_variant_get (parameters, "(&s)", &code);
  passcode_call (service, invocation, "Check", code, NULL, know_who_checks);
}

static void
try_password_thread (GTask *task, gpointer source, gpointer data, GCancellable *cancellable)
{
  Call *call = data;
  const SystemTries tries = tries_now (call);
  g_autoptr (GError) error = NULL;
  gboolean may;
  if (!system_password_try (&tries, call->caller->uid, call->secret, &may, &error))
    g_warning ("cannot count the passwords of %s: %s", who (call->caller), error->message);
  g_task_return_boolean (task, may);
}

static void
tried_password (GObject *source, GAsyncResult *result, gpointer data)
{
  Call *call = data;
  gboolean may = g_task_propagate_boolean (G_TASK (result), NULL);
  if (!may)
    g_message ("the password of %s: it has to wait", who (call->caller));
  reply (call->service, call->invocation, g_variant_new ("(b)", may));
  call_free (call);
}

static void
know_who_tries (GObject *source, GAsyncResult *result, gpointer data)
{
  if (passcode_caller (data, result))
    work_on (data, try_password_thread, tried_password);
}

static void
try_password (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  const char *password;
  g_variant_get (parameters, "(&s)", &password);
  passcode_call (service, invocation, "Try", password, NULL, know_who_tries);
}

/* Whether it is the caller's password. A wrong one takes two seconds, and one
 * is looked at after another, so that asking at once wins nothing. */
static gboolean
prove_password (Call *call, const char *password)
{
  g_mutex_lock (&call->service->renewing);
  gboolean right = system_password_right (call->service->config->shadow, call->caller->user, password);
  if (!right)
    g_usleep (2 * G_USEC_PER_SEC);
  g_mutex_unlock (&call->service->renewing);
  return right;
}

static void
renew_passcode_thread (GTask *task, gpointer source, gpointer data, GCancellable *cancellable)
{
  Call *call = data;
  const SystemConfig *config = call->service->config;
  GError *error = NULL;
  gboolean right = prove_password (call, call->secret);
  const SystemTries tries = tries_now (call);
  if (right)
    system_keys_seen (&tries, call->caller->user, call->caller->uid, SYSTEM_TRIES_PASSWORD, call->secret);
  if (right && !system_password_was_right (&tries, call->caller->uid, &error))
    g_task_return_error (task, error);
  else
    g_task_return_boolean (task, right && system_passcode_usable (config->passcodes, call->caller->user,
                                                                  call->caller->uid));
}

static void
renewed_passcode (GObject *source, GAsyncResult *result, gpointer data)
{
  Call *call = data;
  g_autoptr (GError) error = NULL;
  gboolean renewed = g_task_propagate_boolean (G_TASK (result), &error);
  if (error == NULL)
    reply (call->service, call->invocation, g_variant_new ("(b)", renewed));
  else
    {
      g_warning ("cannot renew the passcode of %s: %s", who (call->caller), error->message);
      reply_error (call->service, call->invocation, error);
    }
  call_free (call);
}

static void
know_who_renews (GObject *source, GAsyncResult *result, gpointer data)
{
  if (passcode_caller (data, result))
    work_on (data, renew_passcode_thread, renewed_passcode);
}

static void
renew_passcode (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  const char *password;
  g_variant_get (parameters, "(&s)", &password);
  passcode_call (service, invocation, "Renew", password, NULL, know_who_renews);
}

static void
confirmed_person (GObject *source, GAsyncResult *result, gpointer data)
{
  Call *call = data;
  if (!passcode_caller (call, result))
    return;
  reply (call->service, call->invocation, NULL);
  call_free (call);
}

static void
confirm_person (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  passcode_call (service, invocation, "Confirm", NULL, SYSTEM_ACTION "confirm", confirmed_person);
}

/* The saved passwords ----------------------------------------------------------------------- */

typedef struct {
  const char *says;
  char *key;
} Opening;

static void
opening_free (gpointer data)
{
  Opening *opening = data;
  system_keys_free (opening->key);
  g_free (opening);
}

/* The key, if it is their passcode, which counts as at the lock screen, or
 * else their password. */
static const char *
find_key (Call *call, const SystemTries *tries, char **key, GError **error)
{
  const char *user = call->caller->user;
  guint uid = call->caller->uid;
  const char *says = "wrong";
  gboolean counted = FALSE;
  if (!system_keys_kept (tries, user, uid))
    return "none";
  gboolean digits = system_passcode_valid (call->secret);
  if (digits && !system_passcode_usable (tries->folder, user, uid))
    says = "password";
  else if (digits)
    {
      SystemPasscodeAnswer answer;
      if (!system_passcode_check (tries, user, uid, call->secret, &answer, error))
        return NULL;
      if (answer == SYSTEM_PASSCODE_RIGHT)
        {
          /* It may be one from before it opened them. */
          system_keys_seen (tries, user, uid, SYSTEM_TRIES_PASSCODE, call->secret);
          *key = system_keys_open (tries, user, uid, SYSTEM_TRIES_PASSCODE, call->secret);
          return *key != NULL ? "right" : "password";
        }
      if (answer == SYSTEM_PASSCODE_WAITS)
        says = "wait";
      else if (answer == SYSTEM_PASSCODE_NEEDS_PASSWORD)
        says = "password";
      else
        counted = TRUE;
    }
  /* One after another, as in prove_password. A wrong passcode that was counted
   * is slow enough. */
  g_mutex_lock (&call->service->renewing);
  *key = system_keys_open (tries, user, uid, SYSTEM_TRIES_PASSWORD, call->secret);
  if (*key == NULL && !counted)
    g_usleep (2 * G_USEC_PER_SEC);
  g_mutex_unlock (&call->service->renewing);
  return *key != NULL ? "right" : says;
}

static void
open_saved_thread (GTask *task, gpointer source, gpointer data, GCancellable *cancellable)
{
  Call *call = data;
  const SystemTries tries = tries_now (call);
  GError *error = NULL;
  Opening *opening = g_new0 (Opening, 1);
  opening->says = find_key (call, &tries, &opening->key, &error);
  if (error != NULL)
    {
      opening_free (opening);
      g_task_return_error (task, error);
      return;
    }
  if (opening->key != NULL)
    {
      system_keys_remember (&tries, call->caller->uid, opening->key);
      g_autoptr (SystemKeyring) keyring = system_keyring_new (call->caller->user, call->service->config->root);
      /* They were never encrypted with it, after a passcode was set or removed
       * and the plug was pulled: then it is the password itself. */
      if (keyring != NULL && system_keyring_open (keyring, opening->key) == SYSTEM_KEYRING_DENIED)
        {
          g_clear_pointer (&opening->key, system_keys_free);
          opening->says = "none";
        }
    }
  g_task_return_pointer (task, opening, opening_free);
}

static void
opened_saved (GObject *source, GAsyncResult *result, gpointer data)
{
  Call *call = data;
  g_autoptr (GError) error = NULL;
  Opening *opening = g_task_propagate_pointer (G_TASK (result), &error);
  if (error == NULL)
    {
      if (opening->key == NULL)
        g_message ("the saved passwords of %s: %s", who (call->caller), opening->says);
      reply (call->service, call->invocation,
             g_variant_new ("(ss)", opening->says, opening->key != NULL ? opening->key : ""));
      opening_free (opening);
    }
  else
    {
      g_warning ("cannot open the saved passwords of %s: %s", who (call->caller), error->message);
      reply_error (call->service, call->invocation, error);
    }
  call_free (call);
}

static void
know_who_opens (GObject *source, GAsyncResult *result, gpointer data)
{
  if (passcode_caller (data, result))
    work_on (data, open_saved_thread, opened_saved);
}

static void
open_saved (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  const char *secret;
  g_variant_get (parameters, "(&s)", &secret);
  passcode_call (service, invocation, "Open", secret, NULL, know_who_opens);
}

/* Set, or without a secret Remove ------------------------------------------------------------ */

static void
change_passcode_thread (GTask *task, gpointer source, gpointer data, GCancellable *cancellable)
{
  Call *call = data;
  const SystemTries tries = tries_now (call);
  const char *user = call->caller->user;
  guint uid = call->caller->uid;
  GError *error = NULL;
  if (!prove_password (call, call->password))
    {
      g_task_return_new_error (task, SYSTEM_ERROR, SYSTEM_ERROR_ACCESS_DENIED, "that is not the password");
      return;
    }
  gboolean done = call->secret != NULL ? system_passcode_set (&tries, user, uid, call->secret, &error)
                                       : system_passcode_remove (&tries, uid, &error);
  if (!done)
    {
      g_task_return_error (task, error);
      return;
    }
  /* The passcode is as it was asked for, also where this does not work. */
  g_autoptr (SystemKeyring) keyring = system_keyring_new (user, call->service->config->root);
  g_autoptr (GError) why = NULL;
  if (keyring != NULL
      && !(call->secret != NULL ? system_keyring_share (keyring, &tries, user, call->password, call->secret, &why)
                                : system_keyring_unshare (keyring, &tries, user, call->password, &why)))
    g_message ("the saved passwords of %s: only the password opens them: %s", who (call->caller), why->message);
  g_task_return_boolean (task, TRUE);
}

static void
changed_passcode (GObject *source, GAsyncResult *result, gpointer data)
{
  Call *call = data;
  g_autoptr (GError) error = NULL;
  if (g_task_propagate_boolean (G_TASK (result), &error))
    {
      g_message ("the passcode of %s: %s", who (call->caller), call->secret != NULL ? "set" : "removed");
      reply (call->service, call->invocation, NULL);
    }
  else
    {
      g_warning ("cannot change the passcode of %s: %s", who (call->caller), error->message);
      reply_error (call->service, call->invocation, error);
    }
  call_free (call);
}

static void
know_who_changes (GObject *source, GAsyncResult *result, gpointer data)
{
  if (passcode_caller (data, result))
    work_on (data, change_passcode_thread, changed_passcode);
}

static void
change_passcode (SystemService *service, GDBusMethodInvocation *invocation, const char *method, const char *code,
                 const char *password)
{
  Call *call = call_new (service, invocation);
  call->method = method;
  call->secret = g_strdup (code);
  call->password = g_strdup (password);
  system_authorize_async (service->bus, invocation, NULL, know_who_changes, call);
}

static void
set_passcode (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  const char *code, *password;
  g_variant_get (parameters, "(&s&s)", &code, &password);
  if (!system_passcode_valid (code))
    {
      g_autoptr (GError) error = g_error_new_literal (SYSTEM_ERROR, SYSTEM_ERROR_INVALID,
                                                      "a passcode is six digits");
      reply_error (service, invocation, error);
      return;
    }
  change_passcode (service, invocation, "Set", code, password);
}

static void
remove_passcode (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  const char *password;
  g_variant_get (parameters, "(&s)", &password);
  change_passcode (service, invocation, "Remove", NULL, password);
}

/* People ------------------------------------------------------------------------------ */

static void
list_thread (GTask *task, gpointer source, gpointer data, GCancellable *cancellable)
{
  Call *call = data;
  GError *error = NULL;
  GVariant *people = system_people_list (call->service->config, &error);
  if (people != NULL)
    g_task_return_pointer (task, people, (GDestroyNotify) g_variant_unref);
  else
    g_task_return_error (task, error);
}

static void
listed_people (GObject *source, GAsyncResult *result, gpointer data)
{
  Call *call = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) people = g_task_propagate_pointer (G_TASK (result), &error);
  if (people != NULL)
    reply (call->service, call->invocation, g_variant_new ("(@a(ussbb))", people));
  else
    reply_error (call->service, call->invocation, error);
  call_free (call);
}

/* Anybody may read /etc/passwd, and so this. */
static void
list_people (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  work_on (call_new (service, invocation), list_thread, listed_people);
}

static void
people_refused (Call *call, const GError *error)
{
  g_warning ("people, %s, as %s asked: %s", call->method, who (call->caller), error->message);
  reply_error (call->service, call->invocation, error);
  call_free (call);
}

static void
change_people_thread (GTask *task, gpointer source, gpointer data, GCancellable *cancellable)
{
  Call *call = data;
  GError *error = NULL;
  g_mutex_lock (&call->service->changing);
  gboolean done = system_people_make (call->service->config, call->caller->uid, call->people, &error);
  g_mutex_unlock (&call->service->changing);
  if (done)
    g_task_return_boolean (task, TRUE);
  else
    g_task_return_error (task, error);
}

static void
changed_people (GObject *source, GAsyncResult *result, gpointer data)
{
  Call *call = data;
  const SystemPeopleChange *change = call->people;
  g_autoptr (GError) error = NULL;
  if (!g_task_propagate_boolean (G_TASK (result), &error))
    {
      people_refused (call, error);
      return;
    }
  g_message ("people, %s: %u, as %s asked", call->method, change->uid, who (call->caller));
  reply (call->service, call->invocation,
         change->kind == SYSTEM_PEOPLE_ADD      ? g_variant_new ("(u)", change->uid)
         : change->kind == SYSTEM_PEOPLE_DELETE ? g_variant_new ("(s)", change->kept)
                                                : NULL);
  call_free (call);
}

static void
authorized_to_change_people (GObject *source, GAsyncResult *result, gpointer data)
{
  Call *call = data;
  g_autoptr (GError) error = NULL;
  g_clear_pointer (&call->caller, system_caller_free);
  call->caller = system_authorize_finish (result, &error);
  if (call->caller != NULL)
    {
      work_on (call, change_people_thread, changed_people);
      return;
    }
  g_info ("not doing people, %s: %s", call->method, error->message);
  reply_error (call->service, call->invocation, error);
  call_free (call);
}

static void
check_people_thread (GTask *task, gpointer source, gpointer data, GCancellable *cancellable)
{
  Call *call = data;
  GError *error = NULL;
  if (system_people_check (call->service->config, call->caller->uid, call->people, &error))
    g_task_return_boolean (task, TRUE);
  else
    g_task_return_error (task, error);
}

/* It can be done: now the password. */
static void
checked_people (GObject *source, GAsyncResult *result, gpointer data)
{
  Call *call = data;
  g_autoptr (GError) error = NULL;
  if (g_task_propagate_boolean (G_TASK (result), &error))
    system_authorize_async (call->service->bus, call->invocation, SYSTEM_ACTION "users",
                            authorized_to_change_people, call);
  else
    people_refused (call, error);
}

static void
know_who_changes_people (GObject *source, GAsyncResult *result, gpointer data)
{
  Call *call = data;
  g_autoptr (GError) error = NULL;
  call->caller = system_authorize_finish (result, &error);
  if (call->caller != NULL)
    {
      work_on (call, check_people_thread, checked_people);
      return;
    }
  reply_error (call->service, call->invocation, error);
  call_free (call);
}

static void
change_people (SystemService *service, GDBusMethodInvocation *invocation, SystemPeopleChange change)
{
  Call *call = call_new (service, invocation);
  call->method = g_dbus_method_invocation_get_method_name (invocation);
  call->people = g_memdup2 (&change, sizeof change);
  system_authorize_async (service->bus, invocation, NULL, know_who_changes_people, call);
}

static void
add_person (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  SystemPeopleChange change = { .kind = SYSTEM_PEOPLE_ADD };
  g_variant_get (parameters, "(sssb)", &change.login, &change.name, &change.password, &change.administrator);
  change_people (service, invocation, change);
}

static void
set_persons_name (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  SystemPeopleChange change = { .kind = SYSTEM_PEOPLE_SET_NAME };
  g_variant_get (parameters, "(us)", &change.uid, &change.name);
  change_people (service, invocation, change);
}

static void
set_persons_type (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  SystemPeopleChange change = { .kind = SYSTEM_PEOPLE_SET_ADMINISTRATOR };
  g_variant_get (parameters, "(ub)", &change.uid, &change.administrator);
  change_people (service, invocation, change);
}

static void
set_persons_password (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  SystemPeopleChange change = { .kind = SYSTEM_PEOPLE_SET_PASSWORD };
  g_variant_get (parameters, "(us)", &change.uid, &change.password);
  change_people (service, invocation, change);
}

static void
delete_person (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation)
{
  SystemPeopleChange change = { .kind = SYSTEM_PEOPLE_DELETE };
  g_variant_get (parameters, "(ub)", &change.uid, &change.keep_files);
  change_people (service, invocation, change);
}

/* D-Bus ------------------------------------------------------------------------------ */

typedef void (*Handler) (SystemService *service, GVariant *parameters, GDBusMethodInvocation *invocation);

static const struct {
  const char *interface;
  const char *name;
  Handler handler;
} METHODS[] = {
  { SYSTEM_SETTINGS, "GetAll", get_all },
  { SYSTEM_SETTINGS, "Get", get_setting },
  { SYSTEM_SETTINGS, "Set", set_setting },
  { SYSTEM_SETTINGS, "ListTimezones", list_timezones },
  { SYSTEM_SETTINGS, "SetTime", set_time },
  { SYSTEM_POWER, "Reboot", reboot },
  { SYSTEM_POWER, "PowerOff", power_off },
  { SYSTEM_POWER, "GetThrottled", get_throttled },
  { SYSTEM_STORAGE, "ClearPackages", clear_packages },
  { SYSTEM_PASSCODE, "Check", check_passcode },
  { SYSTEM_PASSCODE, "Try", try_password },
  { SYSTEM_PASSCODE, "Renew", renew_passcode },
  { SYSTEM_PASSCODE, "Confirm", confirm_person },
  { SYSTEM_PASSCODE, "Open", open_saved },
  { SYSTEM_PASSCODE, "Set", set_passcode },
  { SYSTEM_PASSCODE, "Remove", remove_passcode },
  { SYSTEM_PEOPLE, "List", list_people },
  { SYSTEM_PEOPLE, "Add", add_person },
  { SYSTEM_PEOPLE, "SetName", set_persons_name },
  { SYSTEM_PEOPLE, "SetAdministrator", set_persons_type },
  { SYSTEM_PEOPLE, "SetPassword", set_persons_password },
  { SYSTEM_PEOPLE, "Delete", delete_person },
};

static const struct {
  const char *interface;
  const char *name;
  GVariant *(*get) (SystemService *service);
} PROPERTIES_HANDLED[] = {
  { SYSTEM_POWER, "RestartNeeded", restart_needed },
};

GStrv
system_service_methods (void)
{
  g_autoptr (GStrvBuilder) names = g_strv_builder_new ();
  for (guint i = 0; i < G_N_ELEMENTS (METHODS); i++)
    g_strv_builder_take (names, g_strdup_printf ("%s.%s", METHODS[i].interface, METHODS[i].name));
  return g_strv_builder_end (names);
}

GStrv
system_service_properties (void)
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
  SystemService *service = data;
  begin (service);
  for (guint i = 0; i < G_N_ELEMENTS (METHODS); i++)
    if (g_str_equal (METHODS[i].interface, interface) && g_str_equal (METHODS[i].name, method))
      {
        METHODS[i].handler (service, parameters, invocation);
        return;
      }
  g_autofree char *message = g_strdup_printf ("no method %s", method);
  g_dbus_method_invocation_return_dbus_error (invocation, "org.freedesktop.DBus.Error.UnknownMethod", message);
  end (service);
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

SystemService *
system_service_new (GDBusConnection *bus, SystemConfig *config, guint idle_seconds, GSourceFunc on_idle,
                    gpointer data, GError **error)
{
  g_autoptr (SystemService) service = g_new0 (SystemService, 1);
  service->bus = g_object_ref (bus);
  service->config = config;
  service->config->bus = bus;
  g_mutex_init (&service->changing);
  g_mutex_init (&service->renewing);
  service->idle_seconds = idle_seconds;
  service->on_idle = on_idle;
  service->on_idle_data = data;
  for (guint i = 0; i < G_N_ELEMENTS (INTERFACES); i++)
    if ((service->infos[i] = system_interface_info (INTERFACES[i], error)) == NULL)
      return NULL;
  /* The XML files are the interface: the handlers must match them. */
  g_auto (GStrv) methods = system_service_methods ();
  g_auto (GStrv) properties = system_service_properties ();
  if (!system_check_handlers (service->infos, (const char * const *) methods, (const char * const *) properties,
                              error))
    return NULL;

  service->restart = system_restart_new (config->restart_file);
  for (guint i = 0; i < G_N_ELEMENTS (INTERFACES); i++)
    {
      service->registrations[i] = g_dbus_connection_register_object (bus, SYSTEM_OBJECT_PATH, service->infos[i],
                                                                     &VTABLE, service, NULL, error);
      if (service->registrations[i] == 0)
        return NULL;
    }
  /* Started by D-Bus for a call, which comes next; or by hand. */
  begin (service);
  end (service);
  return g_steal_pointer (&service);
}

guint
system_service_busy (SystemService *service)
{
  return service->busy;
}

void
system_service_free (SystemService *service)
{
  for (guint i = 0; i < G_N_ELEMENTS (service->registrations); i++)
    if (service->registrations[i] != 0)
      g_dbus_connection_unregister_object (service->bus, service->registrations[i]);
  g_clear_handle_id (&service->idle, g_source_remove);
  g_clear_pointer (&service->restart, system_restart_free);
  g_clear_pointer (&service->config, system_config_free);
  for (guint i = 0; service->infos[i] != NULL; i++)
    g_dbus_interface_info_unref (service->infos[i]);
  g_mutex_clear (&service->changing);
  g_mutex_clear (&service->renewing);
  g_object_unref (service->bus);
  g_free (service);
}

char *
system_service_summary (SystemService *service)
{
  g_auto (GStrv) waiting = system_restart_names (service->restart);
  g_autofree char *names = g_strjoinv (", ", waiting);
  return g_strdup_printf ("raspi-config is %s; %s", service->config->raspi_config[0],
                          *waiting != NULL ? names : "no change waits for a restart");
}
