/* A screen that is connected and silent, against a kernel made for the test,
 * which does what drm_sysfs.c and drm_hdmi_state_helper.c (Linux 6.18) do
 * with the words written to a port's status. */

#include "helpers.h"
#include "screens.h"

typedef struct
{
  const char *name;
  bool plugged;     /* The hot-plug line is high. */
  double answers;   /* When the monitor gives its details, in seconds; -1 never. */
  const char *force; /* From cmdline.txt: "on", or NULL. */
  /* The kernel's side. */
  const char *forced;
  bool connected;
  bool details;
  int asked;
} Port;

typedef struct
{
  Port ports[3];
  int n;
  double now;
  bool refuses;     /* Writing fails. */
  bool held;
  GString *events;  /* What the compositor hears: "gone HDMI-A-1 at 2.0". */
} Kernel;

static void
probe (Kernel *kernel, Port *port)
{
  bool was = port->connected;
  port->connected = port->forced != NULL ? strcmp (port->forced, "off") != 0 : port->plugged;
  port->details = false;
  if (port->connected)
    {
      port->asked++;
      port->details = port->plugged && port->answers >= 0 && kernel->now >= port->answers;
    }
  if (was != port->connected)
    {
      g_assert_true (kernel->held);
      g_string_append_printf (kernel->events, "%s%s %s at %.0f", kernel->events->len > 0 ? ", " : "",
                              port->connected ? "back" : "gone", port->name, kernel->now);
    }
}

static size_t
silent (void *data, ScreensPort ports[SCREENS_PORTS])
{
  Kernel *kernel = data;
  size_t n = 0;
  for (int i = 0; i < kernel->n; i++)
    if (kernel->ports[i].connected && !kernel->ports[i].details)
      g_strlcpy (ports[n++].name, kernel->ports[i].name, SCREENS_NAME);
  return n;
}

static Port *
find (Kernel *kernel, const char *name)
{
  for (int i = 0; i < kernel->n; i++)
    if (strcmp (kernel->ports[i].name, name) == 0)
      return &kernel->ports[i];
  g_assert_not_reached ();
}

static bool
forced (void *data, const char *name)
{
  return find (data, name)->force != NULL;
}

static bool
tell (void *data, const char *name, const char *word)
{
  Kernel *kernel = data;
  if (kernel->refuses)
    return false;
  Port *port = find (kernel, name);
  const char *before = port->forced;
  port->forced = strcmp (word, "detect") == 0 ? NULL : word;
  /* A word that changes nothing asks nothing, but for "detect". */
  if (port->forced == NULL || g_strcmp0 (before, port->forced) != 0)
    probe (kernel, port);
  return true;
}

static void
wait_for (void *data, double seconds)
{
  Kernel *kernel = data;
  kernel->now += seconds;
  g_assert_cmpfloat (kernel->now, <, 100000);
}

static void
hold (void *data, bool on)
{
  Kernel *kernel = data;
  g_assert_true (kernel->held != on);
  kernel->held = on;
}

/* As it is just after the screen came back: connected, asked once, silent. */
static Kernel *
kernel_new (Port first, Port second)
{
  Kernel *kernel = g_new0 (Kernel, 1);
  kernel->events = g_string_new (NULL);
  kernel->ports[0] = first;
  kernel->ports[1] = second;
  kernel->n = second.name != NULL ? 2 : 1;
  for (int i = 0; i < kernel->n; i++)
    {
      Port *port = &kernel->ports[i];
      port->forced = port->force;
      port->connected = port->forced != NULL || port->plugged;
      port->details = port->plugged && port->answers == 0;
    }
  return kernel;
}

static bool
run (Kernel *kernel)
{
  const ScreensKernel side = { silent, forced, tell, wait_for, hold, kernel };
  bool ok = screens_run (&side);
  g_assert_false (kernel->held);
  return ok;
}

static void
finish (Kernel *kernel)
{
  g_string_free (kernel->events, TRUE);
  g_free (kernel);
}

#define NONE ((Port) { 0 })

static void
test_nothing_to_do (void)
{
  Kernel *kernel = kernel_new ((Port) { .name = "card1-HDMI-A-1", .plugged = true, .answers = 0 },
                               (Port) { .name = "card1-HDMI-A-2" });
  g_assert_true (run (kernel));
  g_assert_cmpfloat (kernel->now, ==, 0);
  g_assert_cmpstr (kernel->events->str, ==, "");
  g_assert_cmpint (kernel->ports[0].asked + kernel->ports[1].asked, ==, 0);
  finish (kernel);
}

/* The owner's monitor: ready 1.6 seconds after it came back. */
static void
test_set_up_again_once_it_answers (void)
{
  Kernel *kernel = kernel_new ((Port) { .name = "card1-HDMI-A-1", .plugged = true, .answers = 1.6 }, NONE);
  g_assert_true (run (kernel));
  g_assert_cmpstr (kernel->events->str, ==, "gone card1-HDMI-A-1 at 2, back card1-HDMI-A-1 at 3");
  g_assert_true (kernel->ports[0].details);
  g_assert_null (kernel->ports[0].forced);
  finish (kernel);
}

static void
test_asks_again_and_again (void)
{
  Kernel *kernel = kernel_new ((Port) { .name = "card1-HDMI-A-1", .plugged = true, .answers = 20 }, NONE);
  g_assert_true (run (kernel));
  /* After 2, 4, 8, 16 and 32 seconds. */
  g_assert_cmpstr (kernel->events->str, ==, "gone card1-HDMI-A-1 at 32, back card1-HDMI-A-1 at 33");
  g_assert_cmpint (kernel->ports[0].asked, ==, 6);
  finish (kernel);
}

/* An adapter that never says anything keeps its picture. */
static void
test_leaves_a_screen_that_never_answers (void)
{
  Kernel *kernel = kernel_new ((Port) { .name = "card1-HDMI-A-1", .plugged = true, .answers = -1 }, NONE);
  g_assert_true (run (kernel));
  g_assert_cmpstr (kernel->events->str, ==, "");
  g_assert_true (kernel->ports[0].connected);
  g_assert_cmpint (kernel->ports[0].asked, ==, 10);
  g_assert_cmpfloat (kernel->now, ==, 182);
  finish (kernel);
}

/* Forced on in cmdline.txt: "on" again would ask nothing, and the port stays
 * on. An hour later the screen is switched on. */
static void
test_a_forced_port (void)
{
  Kernel *kernel = kernel_new (
    (Port) { .name = "card1-HDMI-A-1", .plugged = true, .answers = 3600, .force = "on" }, NONE);
  g_assert_true (run (kernel));
  g_assert_true (kernel->ports[0].details);
  g_assert_cmpstr (kernel->ports[0].forced, ==, "on");
  g_assert_true (g_str_has_prefix (kernel->events->str, "gone card1-HDMI-A-1 at 36"));
  g_assert_nonnull (strstr (kernel->events->str, ", back card1-HDMI-A-1 at 36"));
  /* Once a minute by then. */
  g_assert_cmpfloat (kernel->now, <=, 3662);
  finish (kernel);
}

/* It gave its details by itself meanwhile: the compositor asked. */
static void
test_leaves_a_screen_that_came_right (void)
{
  Kernel *kernel = kernel_new ((Port) { .name = "card1-HDMI-A-1", .plugged = true, .answers = 1.6 }, NONE);
  const ScreensKernel side = { silent, forced, tell, wait_for, hold, kernel };
  /* The first wait is over, and there is nothing silent any more. */
  kernel->ports[0].details = true;
  g_assert_true (screens_run (&side));
  g_assert_cmpstr (kernel->events->str, ==, "");
  finish (kernel);
}

/* The other screen is not touched. */
static void
test_only_the_silent_one (void)
{
  Kernel *kernel = kernel_new ((Port) { .name = "card1-HDMI-A-1", .plugged = true, .answers = 0 },
                               (Port) { .name = "card1-HDMI-A-2", .plugged = true, .answers = 1 });
  g_assert_true (run (kernel));
  g_assert_cmpstr (kernel->events->str, ==, "gone card1-HDMI-A-2 at 2, back card1-HDMI-A-2 at 3");
  g_assert_cmpint (kernel->ports[0].asked, ==, 0);
  finish (kernel);
}

/* A monitor that answers and then has nothing to say as it is set up: not
 * for ever. */
static Kernel *moody;

static bool
tell_moody (void *data, const char *name, const char *word)
{
  bool ok = tell (data, name, word);
  /* Silent whenever it has just come back. */
  if (moody->held && strcmp (word, "detect") == 0)
    moody->ports[0].details = false;
  return ok;
}

static void
test_set_up_three_times_at_most (void)
{
  moody = kernel_new ((Port) { .name = "card1-HDMI-A-1", .plugged = true, .answers = 1 }, NONE);
  const ScreensKernel side = { silent, forced, tell_moody, wait_for, hold, moody };
  g_assert_true (screens_run (&side));
  int gone = 0;
  for (const char *at = moody->events->str; (at = strstr (at, "gone")) != NULL; at++)
    gone++;
  g_assert_cmpint (gone, ==, 3);
  g_assert_true (moody->ports[0].connected);
  finish (moody);
}

static void
test_the_kernel_refuses (void)
{
  Kernel *kernel = kernel_new ((Port) { .name = "card1-HDMI-A-1", .plugged = true, .answers = 1 }, NONE);
  kernel->refuses = true;
  g_assert_false (run (kernel));
  finish (kernel);
}

/* The kernel's files. */
static void
test_files (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree char *folder = g_dir_make_tmp ("mfruitos-screens-XXXXXX", &error);
  g_assert_no_error (error);
  static const struct { const char *name, *status, *edid; } made[] = {
    { "card1-HDMI-A-1", "connected\n", "" },       { "card1-HDMI-A-2", "disconnected\n", "" },
    { "card2-HDMI-A-3", "connected\n", "details" }, { "card1-Writeback-1", "unknown\n", "" },
    { "card1-DSI-1", "connected\n", "" },          { "card10-HDMI-A-4", "connected\n", "" },
  };
  for (size_t i = 0; i < G_N_ELEMENTS (made); i++)
    {
      g_autofree char *status = g_build_filename (folder, made[i].name, "status", NULL);
      g_autofree char *edid = g_build_filename (folder, made[i].name, "edid", NULL);
      write_file (status, made[i].status);
      write_file (edid, made[i].edid);
    }
  g_autofree char *version = g_build_filename (folder, "version", NULL);
  write_file (version, "drm 1.1.0 20060810\n");

  ScreensPort ports[SCREENS_PORTS];
  g_assert_cmpuint (screens_silent (folder, ports), ==, 2);
  bool first = strcmp (ports[0].name, "card1-HDMI-A-1") == 0;
  g_assert_cmpstr (ports[first ? 0 : 1].name, ==, "card1-HDMI-A-1");
  g_assert_cmpstr (ports[first ? 1 : 0].name, ==, "card10-HDMI-A-4");

  g_assert_true (screens_tell (folder, "card1-HDMI-A-1", "detect"));
  g_autofree char *status = g_build_filename (folder, "card1-HDMI-A-1", "status", NULL);
  g_autofree char *written = read_file (status);
  g_assert_cmpstr (written, ==, "detect");
  g_assert_false (screens_tell (folder, "card1-HDMI-A-9", "detect"));
  /* It makes no files of its own. */
  g_autofree char *other = g_build_filename (folder, "card1-HDMI-A-9", NULL);
  g_assert_false (g_file_test (other, G_FILE_TEST_EXISTS));
  g_assert_cmpuint (screens_silent ("/nonexistent", ports), ==, 0);
  remove_tree (folder);
}

static void
check_forced (const char *line, const char *port, bool expected)
{
  g_autoptr (GError) error = NULL;
  g_autofree char *folder = g_dir_make_tmp ("mfruitos-screens-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree char *cmdline = g_build_filename (folder, "cmdline", NULL);
  write_file (cmdline, line);
  g_assert_true (screens_forced (cmdline, port) == expected);
  remove_tree (folder);
}

static void
test_forced (void)
{
  const char *port = "card1-HDMI-A-1";
  check_forced ("console=tty1 video=HDMI-A-1:1920x1080@60D quiet\n", port, true);
  check_forced ("video=HDMI-A-1:1920x1080@60e\n", port, true);
  check_forced ("video=HDMI-A-1:D\n", port, true);
  check_forced ("video=HDMI-A-1:1920x1080M@60D,margin_left=10\n", port, true);
  check_forced ("video=HDMI-A-1:1920x1080@60\n", port, false);
  check_forced ("video=HDMI-A-1:d\n", port, false);
  check_forced ("video=HDMI-A-1:1920x1080@60,rotate=180\n", port, false);
  check_forced ("video=HDMI-A-2:1920x1080@60D\n", port, false);
  check_forced ("video=HDMI-A-11:1920x1080@60D\n", port, false);
  check_forced ("xvideo=HDMI-A-1:1920x1080@60D quiet\n", port, false);
  /* The last one counts, as it does for the kernel. */
  check_forced ("video=HDMI-A-1:1920x1080@60 video=HDMI-A-1:1920x1080@60D\n", port, true);
  check_forced ("video=HDMI-A-1:1920x1080@60D video=HDMI-A-1:1920x1080@60\n", port, false);
  check_forced ("quiet splash\n", port, false);
  check_forced ("", port, false);
  g_assert_false (screens_forced ("/nonexistent", port));
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/screens/nothing-to-do", test_nothing_to_do);
  g_test_add_func ("/screens/set-up-again", test_set_up_again_once_it_answers);
  g_test_add_func ("/screens/again-and-again", test_asks_again_and_again);
  g_test_add_func ("/screens/never-answers", test_leaves_a_screen_that_never_answers);
  g_test_add_func ("/screens/forced-port", test_a_forced_port);
  g_test_add_func ("/screens/came-right", test_leaves_a_screen_that_came_right);
  g_test_add_func ("/screens/only-the-silent-one", test_only_the_silent_one);
  g_test_add_func ("/screens/three-times", test_set_up_three_times_at_most);
  g_test_add_func ("/screens/refused", test_the_kernel_refuses);
  g_test_add_func ("/screens/files", test_files);
  g_test_add_func ("/screens/forced", test_forced);
  return g_test_run ();
}
