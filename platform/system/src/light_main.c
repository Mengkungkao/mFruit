/* mfruitos-light: what the light of a HAT with one shows (the Whisplay HAT
 * Plus), and org.mfruitos.Light1 on the system bus, which tells the desktop
 * of the warnings that make it blink red. udev starts it when the light is
 * there (70-mfruitos-whisplay.rules): a computer without one never runs it.
 * It belongs to root, so that no app turns the light off or imitates it. See
 * platform/system/README.md. */

#include "authority.h"
#include "guard.h"
#include "light.h"
#include "resources.h"

#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <glib-unix.h>

#define NAME "org.mfruitos.Light1"
#define PATH "/org/mfruitos/Light1"
#define INTERFACE "org.mfruitos.Light1.Warnings"
#define ACTION "org.mfruitos.light1.warnings"

/* How often it looks, in milliseconds, and how long each half of a blink is. */
#define LOOK 1000
#define BLINK 500
/* A drive that is only looked at moves less than this in that time. */
#define MOVED_ON_DRIVE (256 * 1024)
#define MOVED_OVER_SSH (64 * 1024)
/* Copying goes on for so many looks after it was last seen: it comes in
 * bursts. */
#define COPYING_LASTS 3

typedef struct {
  GMainLoop *loop;
  GDBusConnection *bus;
  Guard *guard;
  LightCameras *cameras;
  LightCounts *drives;
  LightCounts *transfers;
  char *system_drive;
  const char *leds, *asound, *blocks, *processes;
  char *handled_file;
  gint64 handled; /* microseconds since 1970: the entry of the log it read last */
  gint64 learn_until;
  guint looks;
  guint copying;
  LightColour colour;
  gboolean lit;
  guint blink;
  GSubprocess *journal;
  int status;
} Light;

typedef struct {
  Light *light;
  char *program;
  char *message;
  gint64 when;
} Entry;

static const char *
from_environment (const char *name, const char *otherwise)
{
  const char *value = g_getenv (name);
  return value != NULL && *value != '\0' ? value : otherwise;
}

/* The light ---------------------------------------------------------------- */

static void
show (Light *light, LightColour colour)
{
  static gboolean told;
  if (!light_show (light->leds, colour) && !told)
    {
      told = TRUE;
      g_warning ("cannot set the light in %s", light->leds);
    }
}

static gboolean
blink (gpointer data)
{
  Light *light = data;
  light->lit = !light->lit;
  show (light, light->lit ? LIGHT_RED : LIGHT_OFF);
  return G_SOURCE_CONTINUE;
}

static void
set_colour (Light *light, LightColour colour)
{
  if (colour == light->colour)
    return;
  g_debug ("light: %s", light_name (colour));
  light->colour = colour;
  g_clear_handle_id (&light->blink, g_source_remove);
  show (light, colour);
  if (colour == LIGHT_RED)
    {
      light->lit = TRUE;
      light->blink = g_timeout_add (BLINK, blink, light);
    }
}

static gboolean
look (gpointer data)
{
  Light *light = data;
  const gboolean warning = guard_warnings (light->guard)->len > 0;
  const gboolean camera = light_cameras_in_use (light->cameras);
  const gboolean microphone = light_microphone (light->asound);
  gboolean copying = light_drives (light->blocks, light->system_drive, light->drives) >= MOVED_ON_DRIVE;
  /* Through every process only every other time. */
  if (light->looks++ % 2 == 0)
    copying = light_transfers (light->processes, light->transfers) >= MOVED_OVER_SSH || copying;
  if (copying)
    light->copying = COPYING_LASTS;
  else if (light->copying > 0)
    light->copying--;
  set_colour (light, light_colour (warning, camera, microphone, light->copying > 0));
  return G_SOURCE_CONTINUE;
}

/* The warnings on the bus -------------------------------------------------- */

static void
changed (Light *light)
{
  g_dbus_connection_emit_signal (light->bus, NULL, PATH, INTERFACE, "Changed", NULL, NULL);
  look (light);
}

static GVariant *
all_warnings (Light *light)
{
  static const char *const kinds[] = { "passwords", "newDevice" };
  GVariantBuilder list;
  g_variant_builder_init (&list, G_VARIANT_TYPE ("a(tsxss)"));
  GPtrArray *warnings = guard_warnings (light->guard);
  for (guint i = 0; i < warnings->len; i++)
    {
      const GuardWarning *one = g_ptr_array_index (warnings, i);
      g_variant_builder_add (&list, "(tsxss)", one->id, kinds[one->kind], one->when, one->who, one->from);
    }
  return g_variant_new ("(a(tsxss))", &list);
}

static void
authorized (GObject *source, GAsyncResult *result, gpointer data)
{
  GDBusMethodInvocation *invocation = data;
  Light *light = g_object_get_data (G_OBJECT (invocation), "light");
  g_autoptr (GError) error = NULL;
  g_autoptr (SystemCaller) caller = system_authorize_finish (result, &error);
  if (caller == NULL)
    {
      const char *name = system_error_dbus_name (error);
      g_dbus_method_invocation_return_dbus_error (invocation, name != NULL ? name : "org.freedesktop.DBus.Error.Failed",
                                                  error->message);
      return;
    }
  if (g_str_equal (g_dbus_method_invocation_get_method_name (invocation), "GetWarnings"))
    {
      g_dbus_method_invocation_return_value (invocation, all_warnings (light));
      return;
    }
  guint64 id;
  g_variant_get (g_dbus_method_invocation_get_parameters (invocation), "(t)", &id);
  if (guard_dismiss (light->guard, id))
    {
      g_info ("warning %" G_GUINT64_FORMAT " put away by user %u", id, caller->uid);
      changed (light);
    }
  /* One that has gone already is what was asked for. */
  g_dbus_method_invocation_return_value (invocation, NULL);
}

static void
called (GDBusConnection *bus, const char *sender, const char *path, const char *interface, const char *method,
        GVariant *parameters, GDBusMethodInvocation *invocation, gpointer data)
{
  g_object_set_data (G_OBJECT (invocation), "light", data);
  system_authorize_async (bus, invocation, ACTION, authorized, invocation);
}

/* The log ------------------------------------------------------------------ */

static gboolean
entry (gpointer data)
{
  Entry *one = data;
  Light *light = one->light;
  if (one->when > light->handled)
    {
      light->handled = one->when;
      g_autofree char *text = g_strdup_printf ("%" G_GINT64_FORMAT "\n", one->when);
      g_file_set_contents_full (light->handled_file, text, -1, G_FILE_SET_CONTENTS_CONSISTENT, 0600, NULL);
      if (guard_entry (light->guard, one->program, one->message, one->when / G_USEC_PER_SEC,
                       one->when < light->learn_until))
        {
          GPtrArray *warnings = guard_warnings (light->guard);
          const GuardWarning *last = g_ptr_array_index (warnings, warnings->len - 1);
          g_message ("warning %" G_GUINT64_FORMAT ": %s", last->id,
                     last->kind == GUARD_PASSWORDS ? "many wrong passwords" : "a login from a device not seen before");
          changed (light);
        }
    }
  g_free (one->program);
  g_free (one->message);
  g_free (one);
  return G_SOURCE_REMOVE;
}

static gboolean
journal_ended (gpointer data)
{
  Light *light = data;
  g_warning ("journalctl ended: nobody tells of the logins");
  light->status = 1;
  g_main_loop_quit (light->loop);
  return G_SOURCE_REMOVE;
}

/* Not g_main_context_invoke(): until the loop runs, that would call it here,
 * in the thread. */
static void
in_main_loop (GSourceFunc function, gpointer data)
{
  g_idle_add_full (G_PRIORITY_DEFAULT, function, data, NULL);
}

/* journalctl's export format, in a thread of its own: a field on each line,
 * and an empty line after each entry. A field that is not plain text has its
 * length before it. */
static gpointer
read_journal (gpointer data)
{
  Light *light = data;
  GInputStream *pipe = g_subprocess_get_stdout_pipe (light->journal);
  g_autoptr (GDataInputStream) lines = g_data_input_stream_new (pipe);
  g_data_input_stream_set_byte_order (lines, G_DATA_STREAM_BYTE_ORDER_LITTLE_ENDIAN);
  Entry one = { .light = light };
  for (;;)
    {
      g_autofree char *line = g_data_input_stream_read_line (lines, NULL, NULL, NULL);
      if (line == NULL)
        break;
      if (*line == '\0')
        {
          if (one.program != NULL && one.message != NULL)
            in_main_loop (entry, g_memdup2 (&one, sizeof one));
          else
            {
              g_free (one.program);
              g_free (one.message);
            }
          one = (Entry) { .light = light };
          continue;
        }
      const char *equals = strchr (line, '=');
      if (equals == NULL)
        {
          g_autoptr (GError) error = NULL;
          guint64 left = g_data_input_stream_read_uint64 (lines, NULL, &error);
          /* And the line's end. */
          for (left = error == NULL ? left + 1 : 0; left > 0;)
            {
              const gssize skipped = g_input_stream_skip (G_INPUT_STREAM (lines), MIN (left, 65536), NULL, NULL);
              if (skipped <= 0)
                break;
              left -= (guint64) skipped;
            }
          continue;
        }
      if (g_str_has_prefix (line, "__REALTIME_TIMESTAMP="))
        one.when = g_ascii_strtoll (equals + 1, NULL, 10);
      else if (g_str_has_prefix (line, "_EXE="))
        {
          g_free (one.program);
          one.program = g_strdup (equals + 1);
        }
      else if (g_str_has_prefix (line, "MESSAGE="))
        {
          g_free (one.message);
          one.message = g_strdup (equals + 1);
        }
    }
  g_free (one.program);
  g_free (one.message);
  in_main_loop (journal_ended, light);
  return NULL;
}

static gboolean
start_journal (Light *light, GError **error)
{
  g_autoptr (GPtrArray) argv = g_ptr_array_new_with_free_func (g_free);
  g_ptr_array_add (argv, g_strdup (from_environment ("MFRUITOS_LIGHT_JOURNALCTL", "journalctl")));
  for (const char *const *word = (const char *const[]) { "--follow", "--boot", "--lines=all", "--quiet", "--output=export",
                                                         "--output-fields=MESSAGE,_EXE", NULL }; *word != NULL; word++)
    g_ptr_array_add (argv, g_strdup (*word));
  for (const char *const *program = guard_programs (); *program != NULL; program++)
    g_ptr_array_add (argv, g_strconcat ("_EXE=", *program, NULL));
  g_ptr_array_add (argv, NULL);
  light->journal = g_subprocess_newv ((const char *const *) argv->pdata, G_SUBPROCESS_FLAGS_STDOUT_PIPE, error);
  if (light->journal == NULL)
    return FALSE;
  g_thread_unref (g_thread_new ("journal", read_journal, light));
  return TRUE;
}

static char *
neighbour (const char *address, gpointer data)
{
  return guard_arp (data, address);
}

/* -------------------------------------------------------------------------- */

static gboolean
stop (gpointer data)
{
  g_main_loop_quit (((Light *) data)->loop);
  return G_SOURCE_CONTINUE;
}

static void
lost (GDBusConnection *bus, const char *name, gpointer data)
{
  Light *light = data;
  g_warning ("cannot own %s on the system bus", name);
  light->status = 1;
  g_main_loop_quit (light->loop);
}

int
main (int argc, char **argv)
{
  if (argc == 2 && g_str_equal (argv[1], "--version"))
    {
      g_print ("mfruitos-light %s\n", SYSTEM_VERSION);
      return 0;
    }
  if (argc > 1)
    {
      g_printerr ("usage: mfruitos-light [--version]\n");
      return 2;
    }

  const char *root = from_environment ("MFRUITOS_LIGHT_ROOT", "");
  g_autofree char *leds = g_strconcat (root, "/sys/class/leds", NULL);
  g_autofree char *asound = g_strconcat (root, "/proc/asound", NULL);
  g_autofree char *blocks = g_strconcat (root, "/sys/block", NULL);
  g_autofree char *processes = g_strconcat (root, "/proc", NULL);
  g_autofree char *devices = g_strconcat (root, "/dev", NULL);
  g_autofree char *arp = g_strconcat (root, "/proc/net/arp", NULL);
  g_autofree char *known = g_build_filename (from_environment ("STATE_DIRECTORY", "/var/lib/mfruitos-light"), "known",
                                             NULL);
  Light light = { .leds = leds, .asound = asound, .blocks = blocks, .processes = processes };
  light.handled_file = g_build_filename (from_environment ("RUNTIME_DIRECTORY", "/run/mfruitos-light"), "handled", NULL);

  g_autoptr (GError) error = NULL;
  light.bus = g_bus_get_sync (G_BUS_TYPE_SYSTEM, NULL, &error);
  g_autoptr (GDBusNodeInfo) node = NULL;
  if (light.bus != NULL)
    {
      g_autoptr (GBytes) xml = g_resource_lookup_data (system_get_resource (), "/org/mfruitos/system/" INTERFACE ".xml",
                                                       G_RESOURCE_LOOKUP_FLAGS_NONE, &error);
      node = xml != NULL ? g_dbus_node_info_new_for_xml (g_bytes_get_data (xml, NULL), &error) : NULL;
    }
  static const GDBusInterfaceVTable calls = { .method_call = called };
  if (node == NULL
      || g_dbus_connection_register_object (light.bus, PATH, node->interfaces[0], &calls, &light, NULL, &error) == 0)
    {
      g_printerr ("mfruitos-light: %s\n", error->message);
      return 1;
    }

  light.loop = g_main_loop_new (NULL, FALSE);
  light.guard = guard_new (known, neighbour, arp);
  light.cameras = light_cameras_new (devices, processes);
  light.drives = light_counts_new ();
  light.transfers = light_counts_new ();
  light.system_drive = light_drive_of ("/sys/dev/block", "/");
  /* Who logged in before this was here belongs here. */
  if (guard_is_new (light.guard))
    {
      light.learn_until = g_get_real_time ();
      guard_keep (light.guard);
    }
  /* Started again: what it read has been said. */
  g_autofree char *handled = NULL;
  if (g_file_get_contents (light.handled_file, &handled, NULL, NULL))
    light.handled = g_ascii_strtoll (handled, NULL, 10);

  show (&light, LIGHT_OFF);
  if (!start_journal (&light, &error))
    {
      g_printerr ("mfruitos-light: %s\n", error->message);
      return 1;
    }
  const guint owner = g_bus_own_name_on_connection (light.bus, NAME, G_BUS_NAME_OWNER_FLAGS_NONE, NULL, lost, &light,
                                                    NULL);
  g_timeout_add (LOOK, look, &light);
  g_unix_signal_add (SIGTERM, stop, &light);
  g_unix_signal_add (SIGINT, stop, &light);
  g_main_loop_run (light.loop);

  show (&light, LIGHT_OFF);
  g_bus_unown_name (owner);
  g_dbus_connection_flush_sync (light.bus, NULL, NULL);
  g_subprocess_force_exit (light.journal);
  /* The thread still reads the pipe: the process ends with it. */
  return light.status;
}
