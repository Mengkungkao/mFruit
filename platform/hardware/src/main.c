/* mfruitos-hardware: org.mfruitos.Hardware1 on the session bus, the board and
 * the USB serial devices, and a notification when one is plugged in. The
 * desktop session starts it (mfruitos-hardware.service). See
 * platform/hardware/README.md. */

#include "service.h"

#include <locale.h>
#include <signal.h>
#include <stdio.h>

#include <glib-unix.h>

/* Whether a debug or info message of another domain (GLib's own) is
 * wanted: only when $G_MESSAGES_DEBUG names it, as GLib does. */
static gboolean
foreign_wanted (const GLogField *fields, gsize n_fields)
{
  const char *domain = NULL;
  for (gsize i = 0; i < n_fields; i++)
    if (g_str_equal (fields[i].key, "GLIB_DOMAIN"))
      domain = fields[i].value;
  if (g_strcmp0 (domain, G_LOG_DOMAIN) == 0)
    return TRUE;
  const char *wanted = g_getenv ("G_MESSAGES_DEBUG");
  if (wanted == NULL)
    return FALSE;
  g_auto (GStrv) names = g_strsplit_set (wanted, " ,", -1);
  return g_strv_contains ((const char * const *) names, "all")
         || (domain != NULL && g_strv_contains ((const char * const *) names, domain));
}

/* The log: under systemd, to the journal with each message's priority;
 * otherwise each message as a line on stderr. Its own debug messages only
 * with --debug; GLib's debug and info messages only as $G_MESSAGES_DEBUG
 * says. */
static GLogWriterOutput
write_log (GLogLevelFlags level, const GLogField *fields, gsize n_fields, gpointer data)
{
  static int journal = -1;
  if ((level & G_LOG_LEVEL_DEBUG) != 0 && !g_log_get_debug_enabled ())
    return G_LOG_WRITER_HANDLED;
  if ((level & (G_LOG_LEVEL_DEBUG | G_LOG_LEVEL_INFO)) != 0 && !foreign_wanted (fields, n_fields))
    return G_LOG_WRITER_HANDLED;
  if (journal < 0)
    journal = g_log_writer_is_journald (fileno (stderr));
  if (journal && g_log_writer_journald (level, fields, n_fields, data) == G_LOG_WRITER_HANDLED)
    return G_LOG_WRITER_HANDLED;
  for (gsize i = 0; i < n_fields; i++)
    if (g_str_equal (fields[i].key, "MESSAGE"))
      {
        if (fields[i].length < 0)
          fprintf (stderr, "%s\n", (const char *) fields[i].value);
        else
          fprintf (stderr, "%.*s\n", (int) fields[i].length, (const char *) fields[i].value);
        fflush (stderr);
      }
  return G_LOG_WRITER_HANDLED;
}

/* An ESP32 with its own USB is gone for about a second when it restarts. */
#define RETURN_MS 3000

typedef struct {
  GMainLoop *loop;
  HardwareService *service;
  int status;
} State;

static void
acquired (GDBusConnection *bus, const char *name, gpointer data)
{
  State *state = data;
  g_autofree char *summary = hardware_service_summary (state->service);
  g_info ("on the session bus as %s: %s", name, summary);
}

static void
lost (GDBusConnection *bus, const char *name, gpointer data)
{
  State *state = data;
  g_warning ("cannot own %s on the session bus: is another mfruitos-hardware running?", name);
  state->status = 1;
  g_main_loop_quit (state->loop);
}

static gboolean
stop (gpointer data)
{
  State *state = data;
  g_main_loop_quit (state->loop);
  return G_SOURCE_CONTINUE;
}

int
main (int argc, char **argv)
{
  setlocale (LC_ALL, "");
  gboolean version = FALSE, debug = FALSE;
  const GOptionEntry options[] = {
    { "version", 0, 0, G_OPTION_ARG_NONE, &version, "Show the version and exit", NULL },
    { "debug", 0, 0, G_OPTION_ARG_NONE, &debug, "Log what changes, as well as what happens", NULL },
    G_OPTION_ENTRY_NULL,
  };
  g_autoptr (GOptionContext) context = g_option_context_new (NULL);
  g_option_context_set_summary (context,
                                "org.mfruitos.Hardware1 on the session bus: the board, and the USB serial "
                                "devices, with a notification when one is plugged in. The desktop session "
                                "starts it.");
  g_option_context_add_main_entries (context, options, NULL);
  g_autoptr (GError) error = NULL;
  if (!g_option_context_parse (context, &argc, &argv, &error))
    {
      g_printerr ("mfruitos-hardware: %s\n", error->message);
      return 2;
    }
  if (version)
    {
      g_print ("mfruitos-hardware %s\n", HARDWARE_VERSION);
      return 0;
    }

  g_log_set_debug_enabled (debug || g_strcmp0 (g_getenv ("MFRUITOS_HARDWARE_DEBUG"), "1") == 0);
  g_log_set_writer_func (write_log, NULL, NULL);

  g_autoptr (GDBusConnection) bus = g_bus_get_sync (G_BUS_TYPE_SESSION, NULL, &error);
  /* For tests: a computer made of files, and shorter waits. */
  const char *root = g_getenv ("MFRUITOS_HARDWARE_ROOT"), *facts = g_getenv ("MFRUITOS_HARDWARE_DATA");
  const char *wait = g_getenv ("MFRUITOS_HARDWARE_RETURN_MS");
  const guint return_ms = wait != NULL ? (guint) g_ascii_strtoull (wait, NULL, 10) : RETURN_MS;
  State state = { 0 };
  if (bus != NULL)
    state.service = hardware_service_new (bus, root != NULL ? root : "", facts != NULL ? facts : HARDWARE_FACTS,
                                          return_ms, &error);
  if (state.service == NULL)
    {
      g_printerr ("mfruitos-hardware: %s\n", error->message);
      return 1;
    }

  state.loop = g_main_loop_new (NULL, FALSE);
  guint owner = g_bus_own_name_on_connection (bus, HARDWARE_BUS_NAME, G_BUS_NAME_OWNER_FLAGS_NONE, acquired, lost,
                                              &state, NULL);
  g_unix_signal_add (SIGTERM, stop, &state);
  g_unix_signal_add (SIGINT, stop, &state);
  g_main_loop_run (state.loop);

  g_bus_unown_name (owner);
  hardware_service_free (state.service);
  g_dbus_connection_flush_sync (bus, NULL, NULL);
  g_main_loop_unref (state.loop);
  return state.status;
}
