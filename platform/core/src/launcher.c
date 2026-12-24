#include "launcher.h"

#include "units.h"

#include <string.h>

#define SYSTEMD "org.freedesktop.systemd1"
#define SYSTEMD_PATH "/org/freedesktop/systemd1"
#define MANAGER "org.freedesktop.systemd1.Manager"
#define UNIT "org.freedesktop.systemd1.Unit"
#define SERVICE "org.freedesktop.systemd1.Service"
#define PROPERTIES "org.freedesktop.DBus.Properties"
/* How long systemd may take to start an app's program. */
#define START_TIMEOUT_S 30
#define CALL_TIMEOUT_MS 25000
/* Jobs that ended before their start was answered, kept for it. */
#define FINISHED_KEPT 64

static const char *const PATTERNS[] = { "app-*.service", "app-*.scope", NULL };
/* The states in which an app's unit counts as running. */
static const char *const RUNNING_STATES[] = { "active", "activating", "reloading", NULL };

struct CoreLauncher {
  GDBusConnection *bus;
  CoreRunningChanged changed;
  gpointer changed_data;
  GHashTable *units;     /* the active app units, by name */
  GHashTable *children;  /* process ID -> desktop file ID, started directly */
  GHashTable *jobs;      /* systemd job path -> Start, waiting for its end */
  GHashTable *finished;  /* job path -> result, for a job that ended early */
  GQueue *finished_order;
  gboolean systemd;
  gboolean refreshing;
  gboolean refresh_again;
  guint manager_signal;
  guint unit_signal;
  guint watch;
  GCancellable *cancellable;
};

static void refresh (CoreLauncher *launcher);

static GHashTable *
new_set (void)
{
  return g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
}

static gboolean
cancelled (GError *error)
{
  return g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
}

/* Which apps run ---------------------------------------------------------------- */

gboolean
core_launcher_uses_systemd (CoreLauncher *launcher)
{
  return launcher->systemd;
}

static int
compare_strings (const void *a, const void *b)
{
  return strcmp (*(char * const *) a, *(char * const *) b);
}

GStrv
core_launcher_running (CoreLauncher *launcher, GHashTable *known)
{
  g_autoptr (GHashTable) found = g_hash_table_new (g_str_hash, g_str_equal);
  GHashTableIter iter;
  gpointer key, value;
  g_hash_table_iter_init (&iter, launcher->units);
  while (g_hash_table_iter_next (&iter, &key, NULL))
    {
      const char *id = core_app_of_unit (key, known);
      if (id != NULL)
        g_hash_table_add (found, (gpointer) id);
    }
  g_hash_table_iter_init (&iter, launcher->children);
  while (g_hash_table_iter_next (&iter, NULL, &value))
    if (g_hash_table_contains (known, value))
      g_hash_table_add (found, value);
  g_autofree char **ids = (char **) g_hash_table_get_keys_as_array (found, NULL);
  GStrv running = g_strdupv (ids);
  qsort (running, g_strv_length (running), sizeof (char *), compare_strings);
  return running;
}

/* The active units in ListUnitsByPatterns' answer. */
static GHashTable *
active (GVariant *reply)
{
  GHashTable *units = new_set ();
  g_autoptr (GVariant) rows = g_variant_get_child_value (reply, 0);
  GVariantIter iter;
  const char *name, *state;
  g_variant_iter_init (&iter, rows);
  while (g_variant_iter_next (&iter, "(&s&s&s&s&s&s&ou&s&o)", &name, NULL, NULL, &state, NULL, NULL, NULL, NULL,
                              NULL, NULL))
    if (g_strv_contains (RUNNING_STATES, state))
      g_hash_table_add (units, g_strdup (name));
  return units;
}

static gboolean
same_set (GHashTable *a, GHashTable *b)
{
  if (g_hash_table_size (a) != g_hash_table_size (b))
    return FALSE;
  GHashTableIter iter;
  gpointer key;
  g_hash_table_iter_init (&iter, a);
  while (g_hash_table_iter_next (&iter, &key, NULL))
    if (!g_hash_table_contains (b, key))
      return FALSE;
  return TRUE;
}

static GVariant *
list_units_parameters (void)
{
  return g_variant_new ("(^as^as)", (const char *const[]) { NULL }, PATTERNS);
}

static gboolean
has_systemd (CoreLauncher *launcher)
{
  g_autoptr (GVariant) reply = g_dbus_connection_call_sync (
    launcher->bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "NameHasOwner",
    g_variant_new ("(s)", SYSTEMD), G_VARIANT_TYPE ("(b)"), G_DBUS_CALL_FLAGS_NONE, CALL_TIMEOUT_MS, NULL, NULL);
  gboolean owned = FALSE;
  if (reply != NULL)
    g_variant_get (reply, "(b)", &owned);
  return owned;
}

/* systemd sends its unit and job signals only while a client has
 * subscribed. The first time, before the service takes its name, the units
 * are read at once, so that its first answer already knows the apps that
 * run. */
static void
subscribe (CoreLauncher *launcher, gboolean first)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) reply = g_dbus_connection_call_sync (
    launcher->bus, SYSTEMD, SYSTEMD_PATH, MANAGER, "Subscribe", NULL, NULL, G_DBUS_CALL_FLAGS_NONE,
    CALL_TIMEOUT_MS, NULL, &error);
  if (reply == NULL)
    {
      g_autofree char *name = g_dbus_error_get_remote_error (error);
      if (name == NULL || strstr (name, "AlreadySubscribed") == NULL)
        g_warning ("cannot follow systemd's units: %s", error->message);
    }
  if (!first)
    {
      refresh (launcher);
      return;
    }
  g_autoptr (GError) list_error = NULL;
  g_autoptr (GVariant) units = g_dbus_connection_call_sync (
    launcher->bus, SYSTEMD, SYSTEMD_PATH, MANAGER, "ListUnitsByPatterns", list_units_parameters (),
    G_VARIANT_TYPE ("(a(ssssssouso))"), G_DBUS_CALL_FLAGS_NONE, CALL_TIMEOUT_MS, NULL, &list_error);
  if (units == NULL)
    {
      g_warning ("cannot list the app units: %s", list_error->message);
      return;
    }
  g_hash_table_unref (launcher->units);
  launcher->units = active (units);
}

static void
appeared (GDBusConnection *bus, const char *name, const char *owner, gpointer data)
{
  CoreLauncher *launcher = data;
  if (launcher->systemd)
    return;
  g_info ("the systemd user manager is on the bus: apps start as its services");
  launcher->systemd = TRUE;
  subscribe (launcher, FALSE);
}

static void
vanished (GDBusConnection *bus, const char *name, gpointer data)
{
  CoreLauncher *launcher = data;
  if (launcher->systemd)
    g_info ("the systemd user manager left the bus: apps start directly");
  launcher->systemd = FALSE;
  if (g_hash_table_size (launcher->units) > 0)
    {
      g_hash_table_remove_all (launcher->units);
      launcher->changed (launcher->changed_data);
    }
}

static void
listed (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) reply = g_dbus_connection_call_finish (G_DBUS_CONNECTION (source), result, &error);
  if (cancelled (error))
    return;
  CoreLauncher *launcher = data;
  launcher->refreshing = FALSE;
  if (reply == NULL)
    g_warning ("cannot list the app units: %s", error->message);
  else
    {
      g_autoptr (GHashTable) units = active (reply);
      if (!same_set (units, launcher->units))
        {
          g_hash_table_unref (launcher->units);
          launcher->units = g_steal_pointer (&units);
          launcher->changed (launcher->changed_data);
        }
    }
  if (launcher->refresh_again)
    {
      launcher->refresh_again = FALSE;
      refresh (launcher);
    }
}

/* Reads the app units that are loaded again; one read at a time. */
static void
refresh (CoreLauncher *launcher)
{
  if (!launcher->systemd)
    return;
  if (launcher->refreshing)
    {
      launcher->refresh_again = TRUE;
      return;
    }
  launcher->refreshing = TRUE;
  g_dbus_connection_call (launcher->bus, SYSTEMD, SYSTEMD_PATH, MANAGER, "ListUnitsByPatterns",
                          list_units_parameters (), G_VARIANT_TYPE ("(a(ssssssouso))"), G_DBUS_CALL_FLAGS_NONE,
                          CALL_TIMEOUT_MS, launcher->cancellable, listed, launcher);
}

/* Starting through systemd ------------------------------------------------------- */

/* One launch: its commands, started one each. */
typedef struct {
  guint left;
  guint32 *pids;
  char *error;
  CoreLaunchDone done;
  gpointer user_data;
} Launch;

static void
launch_started (Launch *launch, guint index, guint32 pid, const char *error)
{
  launch->pids[index] = pid;
  if (error != NULL && launch->error == NULL)
    launch->error = g_strdup (error);
  if (--launch->left > 0)
    return;
  launch->done (launch->error != NULL ? 0 : launch->pids[0], launch->error, launch->user_data);
  g_free (launch->pids);
  g_free (launch->error);
  g_free (launch);
}

/* One command started as a transient unit. Referenced by the call in
 * flight or the job it waits for, and by its timer. */
typedef struct {
  CoreLauncher *launcher;
  Launch *launch;
  guint index;
  CoreDesktopEntry *entry;
  char *unit;
  gint64 began;
  guint timer;
  gboolean finished;
} Start;

static Start *
start_ref (Start *start)
{
  return g_rc_box_acquire (start);
}

static void
start_clear (Start *start)
{
  core_desktop_entry_unref (start->entry);
  g_free (start->unit);
}

static void
start_unref (Start *start)
{
  g_rc_box_release_full (start, (GDestroyNotify) start_clear);
}

G_DEFINE_AUTOPTR_CLEANUP_FUNC (Start, start_unref)

static void
finish (Start *start, guint32 pid, const char *error)
{
  if (start->finished)
    return;
  start->finished = TRUE;
  if (start->timer != 0)
    {
      guint timer = start->timer;
      start->timer = 0;
      g_source_remove (timer);
    }
  if (error != NULL)
    g_warning ("cannot start %s: %s", start->entry->id, error);
  else
    g_info ("started %s as %s (PID %u) in %.0f ms", start->entry->id, start->unit, pid,
            (double) (g_get_monotonic_time () - start->began) / 1000);
  launch_started (start->launch, start->index, pid, error);
}

static gboolean
timed_out (gpointer data)
{
  Start *start = data;
  start->timer = 0;
  g_autofree char *error = g_strdup_printf ("systemd did not start %s within %d seconds", start->unit,
                                            START_TIMEOUT_S);
  finish (start, 0, error);
  return G_SOURCE_REMOVE;
}

/* Reading the process ID that a unit started, then letting systemd unload
 * the unit (AddRef kept it). */
typedef struct {
  GCancellable *cancellable;
  char *unit;
  char *path;
  Start *start;  /* finished with the process ID; NULL to only let go */
} MainPid;

/* Ends the read; with the service stopping (cancelled) the start is not
 * finished. */
static void
main_pid_done (MainPid *read, guint32 pid, gboolean stopping)
{
  if (read->start != NULL)
    {
      if (!stopping)
        finish (read->start, pid, NULL);
      start_unref (read->start);
    }
  g_object_unref (read->cancellable);
  g_free (read->unit);
  g_free (read->path);
  g_free (read);
}

static void
unreffed (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autofree char *unit = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) reply = g_dbus_connection_call_finish (G_DBUS_CONNECTION (source), result, &error);
  if (reply == NULL && !cancelled (error))
    g_debug ("cannot let go of %s: %s", unit, error->message);
}

static void
got_pid (GObject *source, GAsyncResult *result, gpointer data)
{
  MainPid *read = data;
  GDBusConnection *bus = G_DBUS_CONNECTION (source);
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) reply = g_dbus_connection_call_finish (bus, result, &error);
  guint32 pid = 0;
  if (reply != NULL)
    {
      g_autoptr (GVariant) value = NULL;
      g_variant_get (reply, "(v)", &value);
      if (g_variant_is_of_type (value, G_VARIANT_TYPE_UINT32))
        pid = g_variant_get_uint32 (value);
    }
  if (cancelled (error))
    {
      main_pid_done (read, 0, TRUE);
      return;
    }
  g_dbus_connection_call (bus, SYSTEMD, read->path, UNIT, "Unref", NULL, NULL, G_DBUS_CALL_FLAGS_NONE,
                          CALL_TIMEOUT_MS, read->cancellable, unreffed, g_strdup (read->unit));
  main_pid_done (read, pid, FALSE);
}

static void
got_unit (GObject *source, GAsyncResult *result, gpointer data)
{
  MainPid *read = data;
  GDBusConnection *bus = G_DBUS_CONNECTION (source);
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) reply = g_dbus_connection_call_finish (bus, result, &error);
  if (reply == NULL)
    {
      main_pid_done (read, 0, cancelled (error));
      return;
    }
  g_variant_get (reply, "(o)", &read->path);
  g_dbus_connection_call (bus, SYSTEMD, read->path, PROPERTIES, "Get",
                          g_variant_new ("(ss)", SERVICE, "ExecMainPID"), G_VARIANT_TYPE ("(v)"),
                          G_DBUS_CALL_FLAGS_NONE, CALL_TIMEOUT_MS, read->cancellable, got_pid, read);
}

/* finish()es start (if not NULL) with the process ID the unit started
 * (ExecMainPID, which stays when the process has ended), or 0 if it cannot
 * be read. */
static void
read_main_pid (CoreLauncher *launcher, const char *unit, Start *start)
{
  MainPid *read = g_new0 (MainPid, 1);
  read->cancellable = g_object_ref (launcher->cancellable);
  read->unit = g_strdup (unit);
  read->start = start != NULL ? start_ref (start) : NULL;
  g_dbus_connection_call (launcher->bus, SYSTEMD, SYSTEMD_PATH, MANAGER, "GetUnit", g_variant_new ("(s)", unit),
                          G_VARIANT_TYPE ("(o)"), G_DBUS_CALL_FLAGS_NONE, CALL_TIMEOUT_MS, launcher->cancellable,
                          got_unit, read);
}

static void
job_ended (Start *start, const char *result)
{
  if (g_str_equal (result, "done"))
    {
      read_main_pid (start->launcher, start->unit, start);
      return;
    }
  read_main_pid (start->launcher, start->unit, NULL);
  g_autofree char *error = g_strdup_printf ("systemd could not start %s (%s); see journalctl --user -u '%s'",
                                            start->unit, result, start->unit);
  finish (start, 0, error);
}

static void
queued (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (Start) start = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) reply = g_dbus_connection_call_finish (G_DBUS_CONNECTION (source), result, &error);
  if (cancelled (error))
    return;
  if (reply == NULL)
    {
      g_dbus_error_strip_remote_error (error);
      g_autofree char *message = g_strdup_printf ("systemd refused to start %s: %s", start->unit, error->message);
      finish (start, 0, message);
      return;
    }
  CoreLauncher *launcher = start->launcher;
  const char *job;
  g_variant_get (reply, "(&o)", &job);
  g_autofree char *key = NULL, *ended = NULL;
  if (g_hash_table_steal_extended (launcher->finished, job, (gpointer *) &key, (gpointer *) &ended))
    {
      GList *link = g_queue_find_custom (launcher->finished_order, job, (GCompareFunc) strcmp);
      g_free (link->data);
      g_queue_delete_link (launcher->finished_order, link);
      job_ended (start, ended);
    }
  else
    g_hash_table_insert (launcher->jobs, g_strdup (job), g_steal_pointer (&start));
}

static void
start_unit (CoreLauncher *launcher, Launch *launch, guint index, CoreDesktopEntry *entry, char **argv,
            const char *directory, const char * const *environment)
{
  g_autofree char *program = g_path_is_absolute (argv[0]) ? g_strdup (argv[0]) : g_find_program_in_path (argv[0]);
  if (program == NULL)
    {
      g_autofree char *error = g_strdup_printf ("%s is not installed", argv[0]);
      launch_started (launch, index, 0, error);
      return;
    }
  g_autofree char *random = g_strdup_printf ("%08x", g_random_int ());
  Start *start = g_rc_box_new0 (Start);
  start->launcher = launcher;
  start->launch = launch;
  start->index = index;
  start->entry = core_desktop_entry_ref (entry);
  start->unit = core_service_name (entry->id, random);
  start->began = g_get_monotonic_time ();

  g_autofree char *base = core_without_suffix (entry->id);
  GVariantBuilder properties;
  g_variant_builder_init (&properties, G_VARIANT_TYPE ("a(sv)"));
  g_variant_builder_add (&properties, "(sv)", "Description",
                         g_variant_new_string (*entry->name != '\0' ? entry->name : base));
  GVariantBuilder exec;
  g_variant_builder_init (&exec, G_VARIANT_TYPE ("a(sasb)"));
  g_variant_builder_add (&exec, "(s^asb)", program, argv, FALSE);
  g_variant_builder_add (&properties, "(sv)", "ExecStart", g_variant_builder_end (&exec));
  /* The job ends once the program runs, or fails if it cannot. */
  g_variant_builder_add (&properties, "(sv)", "Type", g_variant_new_string ("exec"));
  /* The app runs until its last process ends, not its first. */
  g_variant_builder_add (&properties, "(sv)", "ExitType", g_variant_new_string ("cgroup"));
  g_variant_builder_add (&properties, "(sv)", "Slice", g_variant_new_string ("app.slice"));
  g_variant_builder_add (&properties, "(sv)", "CollectMode", g_variant_new_string ("inactive-or-failed"));
  g_variant_builder_add (&properties, "(sv)", "WorkingDirectory", g_variant_new_string (directory));
  /* Kept loaded, though it ends at once, until its process ID is read (and
   * its failure, if it failed); then Unref. */
  g_variant_builder_add (&properties, "(sv)", "AddRef", g_variant_new_boolean (TRUE));
  if (environment != NULL && environment[0] != NULL)
    g_variant_builder_add (&properties, "(sv)", "Environment", g_variant_new_strv (environment, -1));

  start->timer = g_timeout_add_seconds_full (G_PRIORITY_DEFAULT, START_TIMEOUT_S, timed_out, start_ref (start),
                                             (GDestroyNotify) start_unref);
  g_dbus_connection_call (launcher->bus, SYSTEMD, SYSTEMD_PATH, MANAGER, "StartTransientUnit",
                          g_variant_new ("(ssa(sv)a(sa(sv)))", start->unit, "fail", &properties, NULL),
                          G_VARIANT_TYPE ("(o)"), G_DBUS_CALL_FLAGS_NONE, CALL_TIMEOUT_MS, launcher->cancellable,
                          queued, start);
}

static void
manager_signal (GDBusConnection *bus, const char *sender, const char *path, const char *interface,
                const char *signal, GVariant *parameters, gpointer data)
{
  CoreLauncher *launcher = data;
  if (g_str_equal (signal, "UnitNew") || g_str_equal (signal, "UnitRemoved"))
    {
      const char *unit;
      g_variant_get (parameters, "(&s&o)", &unit, NULL);
      if (g_str_has_prefix (unit, "app-"))
        refresh (launcher);
    }
  else if (g_str_equal (signal, "JobRemoved") && g_variant_is_of_type (parameters, G_VARIANT_TYPE ("(uoss)")))
    {
      const char *job, *unit, *result;
      g_variant_get (parameters, "(u&o&s&s)", NULL, &job, &unit, &result);
      Start *start = NULL;
      g_autofree char *key = NULL;
      if (g_hash_table_steal_extended (launcher->jobs, job, (gpointer *) &key, (gpointer *) &start))
        {
          job_ended (start, result);
          start_unref (start);
        }
      else if (!g_hash_table_contains (launcher->finished, job))
        {
          if (g_hash_table_size (launcher->finished) >= FINISHED_KEPT)
            {
              char *oldest = g_queue_pop_head (launcher->finished_order);
              g_hash_table_remove (launcher->finished, oldest);
              g_free (oldest);
            }
          g_hash_table_insert (launcher->finished, g_strdup (job), g_strdup (result));
          g_queue_push_tail (launcher->finished_order, g_strdup (job));
        }
      if (g_str_has_prefix (unit, "app-"))
        refresh (launcher);
    }
}

static void
unit_changed (GDBusConnection *bus, const char *sender, const char *path, const char *interface,
              const char *signal, GVariant *parameters, gpointer data)
{
  g_autofree char *unit = core_unit_of_path (path);
  if (g_str_has_prefix (unit, "app-"))
    refresh (data);
}

/* Starting directly ------------------------------------------------------------- */

static void
exited (GPid pid, int status, gpointer data)
{
  CoreLauncher *launcher = data;
  const char *id = g_hash_table_lookup (launcher->children, GINT_TO_POINTER (pid));
  g_debug ("%s (PID %d) ended", id != NULL ? id : "an app", pid);
  g_hash_table_remove (launcher->children, GINT_TO_POINTER (pid));
  g_spawn_close_pid (pid);
  launcher->changed (launcher->changed_data);
}

static void
spawn (CoreLauncher *launcher, Launch *launch, guint index, CoreDesktopEntry *entry, char **argv,
       const char *directory, const char * const *environment)
{
  g_auto (GStrv) envp = g_get_environ ();
  for (const char * const *line = environment; line != NULL && *line != NULL; line++)
    {
      g_auto (GStrv) pair = g_strsplit (*line, "=", 2);
      if (pair[0] != NULL && pair[1] != NULL)
        envp = g_environ_setenv (envp, pair[0], pair[1], TRUE);
    }
  gint64 began = g_get_monotonic_time ();
  GPid pid = 0;
  g_autoptr (GError) error = NULL;
  if (!g_spawn_async (directory, argv, envp,
                      G_SPAWN_SEARCH_PATH | G_SPAWN_DO_NOT_REAP_CHILD | G_SPAWN_STDIN_FROM_DEV_NULL, NULL, NULL,
                      &pid, &error))
    {
      g_warning ("cannot start %s: %s", entry->id, error->message);
      launch_started (launch, index, 0, error->message);
      return;
    }
  g_hash_table_insert (launcher->children, GINT_TO_POINTER (pid), g_strdup (entry->id));
  g_child_watch_add (pid, exited, launcher);
  g_info ("started %s directly (PID %d) in %.0f ms", entry->id, pid,
          (double) (g_get_monotonic_time () - began) / 1000);
  launcher->changed (launcher->changed_data);
  launch_started (launch, index, (guint32) pid, NULL);
}

/* The launcher -------------------------------------------------------------------- */

void
core_launcher_launch (CoreLauncher *launcher, CoreDesktopEntry *entry, GPtrArray *commands, const char *directory,
                      const char * const *environment, CoreLaunchDone done, gpointer user_data)
{
  g_return_if_fail (commands->len > 0);
  Launch *launch = g_new0 (Launch, 1);
  launch->left = commands->len;
  launch->pids = g_new0 (guint32, commands->len);
  launch->done = done;
  launch->user_data = user_data;
  for (guint i = 0; i < commands->len; i++)
    {
      char **argv = g_ptr_array_index (commands, i);
      if (launcher->systemd)
        start_unit (launcher, launch, i, entry, argv, directory, environment);
      else
        spawn (launcher, launch, i, entry, argv, directory, environment);
    }
}

CoreLauncher *
core_launcher_new (GDBusConnection *bus, CoreRunningChanged changed, gpointer changed_data)
{
  CoreLauncher *launcher = g_new0 (CoreLauncher, 1);
  launcher->bus = g_object_ref (bus);
  launcher->changed = changed;
  launcher->changed_data = changed_data;
  launcher->units = new_set ();
  launcher->children = g_hash_table_new_full (g_direct_hash, g_direct_equal, NULL, g_free);
  launcher->jobs = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, (GDestroyNotify) start_unref);
  launcher->finished = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
  launcher->finished_order = g_queue_new ();
  launcher->cancellable = g_cancellable_new ();
  launcher->manager_signal = g_dbus_connection_signal_subscribe (
    bus, SYSTEMD, MANAGER, NULL, SYSTEMD_PATH, NULL, G_DBUS_SIGNAL_FLAGS_NONE, manager_signal, launcher, NULL);
  launcher->unit_signal = g_dbus_connection_signal_subscribe (
    bus, SYSTEMD, PROPERTIES, "PropertiesChanged", NULL, UNIT, G_DBUS_SIGNAL_FLAGS_NONE, unit_changed, launcher,
    NULL);
  launcher->systemd = has_systemd (launcher);
  if (launcher->systemd)
    subscribe (launcher, TRUE);
  launcher->watch = g_bus_watch_name_on_connection (bus, SYSTEMD, G_BUS_NAME_WATCHER_FLAGS_NONE, appeared,
                                                    vanished, launcher, NULL);
  return launcher;
}

void
core_launcher_free (CoreLauncher *launcher)
{
  g_cancellable_cancel (launcher->cancellable);
  g_bus_unwatch_name (launcher->watch);
  g_dbus_connection_signal_unsubscribe (launcher->bus, launcher->manager_signal);
  g_dbus_connection_signal_unsubscribe (launcher->bus, launcher->unit_signal);
  g_hash_table_unref (launcher->units);
  g_hash_table_unref (launcher->children);
  g_hash_table_unref (launcher->jobs);
  g_hash_table_unref (launcher->finished);
  g_queue_free_full (launcher->finished_order, g_free);
  g_object_unref (launcher->cancellable);
  g_object_unref (launcher->bus);
  g_free (launcher);
}
