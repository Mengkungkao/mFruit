#include "raspi.h"

#include <signal.h>
#include <unistd.h>

char *
system_raspi_failure (const char * const *args, int status, const char *detail)
{
  g_autofree char *call = g_strjoinv (" ", (char **) args);
  if (detail != NULL && *detail != '\0')
    return g_strdup_printf ("raspi-config nonint %s failed with exit status %d: %s", call, status, detail);
  return g_strdup_printf ("raspi-config nonint %s failed with exit status %d", call, status);
}

/* In the child: a session of its own, so that on a timeout raspi-config and
 * whatever it started (apt-get, say) can be killed together. */
static void
new_session (gpointer data)
{
  setsid ();
}

typedef struct {
  GAsyncResult *result;
  GCancellable *cancellable;
  gboolean timed_out;
} Waiting;

static void
communicated (GObject *source, GAsyncResult *result, gpointer data)
{
  Waiting *waiting = data;
  waiting->result = g_object_ref (result);
}

static gboolean
too_long (gpointer data)
{
  Waiting *waiting = data;
  waiting->timed_out = TRUE;
  g_cancellable_cancel (waiting->cancellable);
  return G_SOURCE_REMOVE;
}

static char *
text_of (GBytes *bytes)
{
  if (bytes == NULL)
    return g_strdup ("");
  gsize size;
  const char *data = g_bytes_get_data (bytes, &size);
  return g_utf8_make_valid (data != NULL ? data : "", (gssize) size);
}

gboolean
system_run (const char * const *argv, const char *call, char **environ, guint timeout, int *status, char **out,
            char **errors, GError **error)
{
  g_autoptr (GSubprocessLauncher) launcher = g_subprocess_launcher_new (
      G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE);
  g_subprocess_launcher_set_environ (launcher, environ);
  g_subprocess_launcher_set_child_setup (launcher, new_session, NULL, NULL);

  g_autoptr (GError) local = NULL;
  g_autoptr (GSubprocess) process = g_subprocess_launcher_spawnv (launcher, argv, &local);
  if (process == NULL)
    {
      if (g_error_matches (local, G_SPAWN_ERROR, G_SPAWN_ERROR_NOENT))
        g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "%s is not installed", argv[0]);
      else
        g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "cannot run %s: %s", argv[0], local->message);
      return FALSE;
    }

  /* No input: where raspi-config would show a whiptail dialog, the dialog
   * fails instead of waiting. The output is read on a main context of this
   * thread's own, which also times the program. */
  GMainContext *context = g_main_context_new ();
  g_main_context_push_thread_default (context);
  Waiting waiting = { NULL, g_cancellable_new (), FALSE };
  g_autoptr (GBytes) nothing = g_bytes_new_static ("", 0);
  g_subprocess_communicate_async (process, nothing, waiting.cancellable, communicated, &waiting);
  GSource *timer = g_timeout_source_new (timeout * 1000);
  g_source_set_callback (timer, too_long, &waiting, NULL);
  g_source_attach (timer, context);
  while (waiting.result == NULL)
    g_main_context_iteration (context, TRUE);
  g_source_destroy (timer);
  g_source_unref (timer);

  g_autoptr (GBytes) stdout_bytes = NULL;
  g_autoptr (GBytes) stderr_bytes = NULL;
  gboolean read = g_subprocess_communicate_finish (process, waiting.result, &stdout_bytes, &stderr_bytes, &local);
  waiting.timed_out = waiting.timed_out && !read;
  if (waiting.timed_out)
    {
      /* The identifier is the PID until the process is reaped. */
      const char *pid = g_subprocess_get_identifier (process);
      if (pid != NULL)
        kill (-(pid_t) g_ascii_strtoll (pid, NULL, 10), SIGKILL);
      g_subprocess_force_exit (process);
    }
  if (!read)
    g_subprocess_wait (process, NULL, NULL);
  g_main_context_pop_thread_default (context);
  /* The result holds sources of the context, and GLib's own threads may
   * still hold the context: with ours the last of the two to go, no thread
   * frees it while another takes a source out of it, which hangs. */
  g_object_unref (waiting.result);
  g_object_unref (waiting.cancellable);
  g_main_context_unref (context);

  if (waiting.timed_out)
    {
      g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "%s did not finish in %u seconds", call, timeout);
      return FALSE;
    }
  if (!read)
    {
      g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "%s: %s", call, local->message);
      return FALSE;
    }
  if (!g_subprocess_get_if_exited (process))
    {
      g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "%s was killed by signal %d", call,
                   g_subprocess_get_term_sig (process));
      return FALSE;
    }
  *status = g_subprocess_get_exit_status (process);
  *out = text_of (stdout_bytes);
  *errors = text_of (stderr_bytes);
  return TRUE;
}

gboolean
system_raspi_run (const SystemConfig *config, const SystemCaller *caller, const char * const *args, int *status,
                  char **out, GError **error)
{
  g_autoptr (GPtrArray) argv = g_ptr_array_new ();
  for (char **word = config->raspi_config; *word != NULL; word++)
    g_ptr_array_add (argv, *word);
  g_ptr_array_add (argv, "nonint");
  for (const char * const *arg = args; *arg != NULL; arg++)
    g_ptr_array_add (argv, (char *) *arg);
  g_ptr_array_add (argv, NULL);

  g_auto (GStrv) environ = g_strdupv (config->environ);
  if (caller != NULL && caller->user != NULL)
    {
      g_autofree char *uid = g_strdup_printf ("%u", caller->uid);
      g_autofree char *gid = g_strdup_printf ("%u", caller->gid);
      environ = g_environ_setenv (environ, "SUDO_USER", caller->user, TRUE);
      environ = g_environ_setenv (environ, "SUDO_UID", uid, TRUE);
      environ = g_environ_setenv (environ, "SUDO_GID", gid, TRUE);
    }

  g_autofree char *words = g_strjoinv (" ", (char **) args);
  g_autofree char *call = g_strconcat ("raspi-config nonint ", words, NULL);
  int code;
  g_autofree char *output = NULL;
  g_autofree char *errors = NULL;
  if (!system_run ((const char * const *) argv->pdata, call, environ, config->timeout, &code, &output, &errors, error))
    return FALSE;
  if (code != 0 && status == NULL)
    {
      const char *detail = *g_strstrip (errors) != '\0' ? errors : g_strstrip (output);
      g_autofree char *message = system_raspi_failure (args, code, detail);
      g_set_error_literal (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, message);
      return FALSE;
    }
  if (status != NULL)
    *status = code;
  if (out != NULL)
    *out = g_steal_pointer (&output);
  return TRUE;
}

gboolean
system_raspi_install (const SystemConfig *config, const char *package, GError **error)
{
  /* Another apt may be at work, such as the daily update: wait for it. */
  const char *const argv[] = { config->apt_get, "-y", "-o", "DPkg::Lock::Timeout=120", "install", package, NULL };
  g_auto (GStrv) environ = g_environ_setenv (g_strdupv (config->environ), "DEBIAN_FRONTEND", "noninteractive", TRUE);
  int code;
  g_autofree char *output = NULL;
  g_autofree char *errors = NULL;
  g_autoptr (GError) failed = NULL;
  if (system_run (argv, "apt-get install", environ, config->timeout, &code, &output, &errors, &failed) && code == 0)
    return TRUE;
  const char *detail = failed != NULL ? failed->message
                       : *g_strstrip (errors) != '\0' ? errors : "apt-get failed";
  g_set_error_literal (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, detail);
  return FALSE;
}

gboolean
system_raspi_flag (const SystemConfig *config, const char *function, gboolean *on, GError **error)
{
  g_autofree char *out = NULL;
  if (!system_raspi_run (config, NULL, (const char * const[]) { function, NULL }, NULL, &out, error))
    return FALSE;
  g_strstrip (out);
  if (g_str_equal (out, "0") || g_str_equal (out, "1"))
    {
      *on = g_str_equal (out, "0");
      return TRUE;
    }
  g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "raspi-config nonint %s printed '%s', not 0 or 1",
               function, out);
  return FALSE;
}
