#include "authority.h"

/* polkit's CheckAuthorization flag that lets it ask for a password. */
#define ALLOW_USER_INTERACTION 1

typedef struct {
  GDBusConnection *bus;
  char *sender;
  char *action;
  gboolean interactive;
  SystemCaller *caller;
} Asking;

static void
asking_free (gpointer data)
{
  Asking *asking = data;
  g_object_unref (asking->bus);
  g_free (asking->sender);
  g_free (asking->action);
  g_clear_pointer (&asking->caller, system_caller_free);
  g_free (asking);
}

static void
checked (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  Asking *asking = g_task_get_task_data (task);
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) reply = g_dbus_connection_call_finish (G_DBUS_CONNECTION (source), result, &error);
  if (reply == NULL)
    {
      g_task_return_new_error (task, SYSTEM_ERROR, SYSTEM_ERROR_ACCESS_DENIED,
                               "cannot ask polkit whether %s is allowed: %s", asking->action, error->message);
      return;
    }
  gboolean authorized, challenge;
  g_autoptr (GVariant) details = NULL;
  g_variant_get (reply, "((bb@a{ss}))", &authorized, &challenge, &details);
  /* polkit says so when the person put its password prompt away. */
  const char *dismissed = NULL;
  g_variant_lookup (details, "polkit.dismissed", "&s", &dismissed);
  if (authorized)
    {
      g_debug ("polkit allows %s for %s (uid %u)", asking->action, asking->sender, asking->caller->uid);
      g_task_return_pointer (task, g_steal_pointer (&asking->caller), (GDestroyNotify) system_caller_free);
    }
  else if (dismissed != NULL && *dismissed != '\0')
    g_task_return_new_error (task, SYSTEM_ERROR, SYSTEM_ERROR_CANCELLED, "the password prompt for %s was put away",
                             asking->action);
  else if (challenge)
    g_task_return_new_error (task, SYSTEM_ERROR, SYSTEM_ERROR_INTERACTIVE,
                             "%s needs a password, and %s", asking->action,
                             asking->interactive ? "there is no polkit authentication agent to ask for it"
                                                 : "the call did not allow asking for it");
  else
    g_task_return_new_error (task, SYSTEM_ERROR, SYSTEM_ERROR_ACCESS_DENIED, "polkit does not allow %s",
                             asking->action);
}

static void
got_user (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  Asking *asking = g_task_get_task_data (task);
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) reply = g_dbus_connection_call_finish (G_DBUS_CONNECTION (source), result, &error);
  if (reply == NULL)
    {
      g_task_return_new_error (task, SYSTEM_ERROR, SYSTEM_ERROR_ACCESS_DENIED, "cannot tell who asked: %s",
                               error->message);
      return;
    }
  guint uid;
  g_variant_get (reply, "(u)", &uid);
  asking->caller = system_caller_new (uid);
  if (uid == 0 || asking->action == NULL)
    {
      g_task_return_pointer (task, g_steal_pointer (&asking->caller), (GDestroyNotify) system_caller_free);
      return;
    }

  GVariantBuilder subject, details;
  g_variant_builder_init (&subject, G_VARIANT_TYPE ("a{sv}"));
  g_variant_builder_add (&subject, "{sv}", "name", g_variant_new_string (asking->sender));
  g_variant_builder_init (&details, G_VARIANT_TYPE ("a{ss}"));
  g_dbus_connection_call (asking->bus, "org.freedesktop.PolicyKit1", "/org/freedesktop/PolicyKit1/Authority",
                          "org.freedesktop.PolicyKit1.Authority", "CheckAuthorization",
                          g_variant_new ("((sa{sv})sa{ss}us)", "system-bus-name", &subject, asking->action, &details,
                                         asking->interactive ? ALLOW_USER_INTERACTION : 0, ""),
                          G_VARIANT_TYPE ("((bba{ss}))"), G_DBUS_CALL_FLAGS_NONE,
                          /* Someone may be typing a password. */
                          asking->interactive ? G_MAXINT : -1, NULL, checked, g_steal_pointer (&task));
}

void
system_authorize_async (GDBusConnection *bus, GDBusMethodInvocation *invocation, const char *action,
                        GAsyncReadyCallback callback, gpointer data)
{
  GTask *task = g_task_new (NULL, NULL, callback, data);
  g_task_set_source_tag (task, system_authorize_async);
  Asking *asking = g_new0 (Asking, 1);
  asking->bus = g_object_ref (bus);
  asking->sender = g_strdup (g_dbus_method_invocation_get_sender (invocation));
  asking->action = g_strdup (action);
  GDBusMessage *message = g_dbus_method_invocation_get_message (invocation);
  asking->interactive = (g_dbus_message_get_flags (message) & G_DBUS_MESSAGE_FLAGS_ALLOW_INTERACTIVE_AUTHORIZATION) != 0;
  g_task_set_task_data (task, asking, asking_free);
  g_dbus_connection_call (bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                          "GetConnectionUnixUser", g_variant_new ("(s)", asking->sender), G_VARIANT_TYPE ("(u)"),
                          G_DBUS_CALL_FLAGS_NONE, -1, NULL, got_user, task);
}

SystemCaller *
system_authorize_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}
