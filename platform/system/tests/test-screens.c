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
  int missed;       /* So often the compositor does not take it when it comes. */
  /* The kernel's side. */
  const char *forced;
  bool connected;
  bool details;
  bool used;
  bool noted;       /* It was in use since it was plugged in. */
  int asked;
} Port;

typedef struct
{
  Port ports[3];
  int n;
  double now;
  bool refuses;     /* Writing fails. */
  bool let_go;      /* cmdline.txt's word counts no more. */
  bool gave_up;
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
      port->used = port->connected && port->missed-- <= 0;
      g_string_append_printf (kernel->events, "%s%s %s at %.0f", kernel->events->len > 0 ? ", " : "",
                              port->connected ? "back" : "gone", port->name, kernel->now);
    }
}

static size_t
list (void *data, ScreensPort ports[SCREENS_PORTS])
{
  Kernel *kernel = data;
  for (int i = 0; i < kernel->n; i++)
    {
      g_strlcpy (ports[i].name, kernel->ports[i].name, SCREENS_NAME);
      ports[i].connected = kernel->ports[i].connected;
      ports[i].answered = kernel->ports[i].connected && kernel->ports[i].details;
      ports[i].used = kernel->ports[i].used;
    }
  return (size_t) kernel->n;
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
  return !((Kernel *) data)->let_go && find (data, name)->force != NULL;
}

static void
let_go (void *data)
{
  ((Kernel *) data)->let_go = true;
}

static bool
gave_up (void *data)
{
  return ((Kernel *) data)->gave_up;
}

static void
give_up (void *data, bool on)
{
  ((Kernel *) data)->gave_up = on;
}

static bool
was_used (void *data, const char *name)
{
  return find (data, name)->noted;
}

static void
note_used (void *data, const char *name, bool on)
{
  find (data, name)->noted = on;
}

static bool
tell (void *data, const char *name, const char *word)
{
  Kernel *kernel = data;
  if (kernel->refuses)
    return false;
  Port *port = find (kernel, name);
  const char *before = port->forced;
  /* Off is only for a moment. */
  g_assert_true (kernel->held || strcmp (word, "off") != 0);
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
      port->used = port->connected && port->missed-- <= 0;
    }
  return kernel;
}

static bool
run (Kernel *kernel)
{
  const ScreensKernel side = { list, forced, let_go, tell, wait_for, hold, gave_up, give_up, was_used, note_used, kernel };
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
 * on, for a monitor that sleeps. An hour later the screen is switched on; from
 * then on it is an ordinary port. */
static void
test_a_forced_port (void)
{
  Kernel *kernel = kernel_new (
    (Port) { .name = "card1-HDMI-A-1", .plugged = true, .answers = 3600, .force = "on" }, NONE);
  g_assert_true (run (kernel));
  g_assert_true (kernel->ports[0].details);
  g_assert_null (kernel->ports[0].forced);
  g_assert_true (kernel->let_go);
  g_assert_true (g_str_has_prefix (kernel->events->str, "gone card1-HDMI-A-1 at 36"));
  g_assert_nonnull (strstr (kernel->events->str, ", back card1-HDMI-A-1 at 36"));
  /* Once a minute by then. */
  g_assert_cmpfloat (kernel->now, <=, 3662);
  finish (kernel);
}

/* It answered as the computer started: nothing to see, and the port follows
 * its plug from then on. */
static void
test_lets_a_forced_port_go (void)
{
  Kernel *kernel = kernel_new (
    (Port) { .name = "card1-HDMI-A-1", .plugged = true, .answers = 0, .force = "on" }, NONE);
  g_assert_true (run (kernel));
  g_assert_null (kernel->ports[0].forced);
  g_assert_true (kernel->let_go);
  g_assert_cmpfloat (kernel->now, ==, 0);
  g_assert_cmpstr (kernel->events->str, ==, "");
  g_assert_cmpint (kernel->ports[0].asked, ==, 1);
  /* Once: the next time there is nothing to let go of. */
  g_assert_true (run (kernel));
  g_assert_cmpint (kernel->ports[0].asked, ==, 1);
  finish (kernel);
}

/* The monitor is on the other port: the one that is forced on has nothing
 * plugged in, and is no screen. */
static void
test_a_forced_port_with_nothing_plugged_in (void)
{
  Kernel *kernel = kernel_new ((Port) { .name = "card1-HDMI-A-1", .answers = -1, .force = "on" },
                               (Port) { .name = "card1-HDMI-A-2", .plugged = true, .answers = 0 });
  g_assert_true (run (kernel));
  g_assert_cmpstr (kernel->events->str, ==, "gone card1-HDMI-A-1 at 0");
  g_assert_cmpfloat (kernel->now, ==, 0);
  g_assert_cmpint (kernel->ports[1].asked, ==, 0);
  finish (kernel);
}

/* The same, but it takes the monitor a while: until then neither is let go. */
static void
test_a_forced_port_waits_for_any_screen (void)
{
  Kernel *kernel = kernel_new ((Port) { .name = "card1-HDMI-A-1", .answers = -1, .force = "on" },
                               (Port) { .name = "card1-HDMI-A-2", .plugged = true, .answers = 7 });
  g_assert_true (run (kernel));
  g_assert_cmpstr (kernel->events->str, ==,
                   "gone card1-HDMI-A-2 at 8, back card1-HDMI-A-2 at 9, gone card1-HDMI-A-1 at 9");
  g_assert_true (kernel->ports[1].details);
  finish (kernel);
}

/* Let go of, and then slow to answer: it is not forced on again, so it can be
 * unplugged. */
static void
test_a_port_that_was_let_go (void)
{
  Kernel *kernel = kernel_new (
    (Port) { .name = "card1-HDMI-A-1", .plugged = true, .answers = -1, .force = "on" }, NONE);
  kernel->let_go = true;
  kernel->ports[0].forced = NULL;
  g_assert_true (run (kernel));
  g_assert_null (kernel->ports[0].forced);
  g_assert_cmpfloat (kernel->now, ==, 182);
  finish (kernel);
}

/* It gave its details by itself meanwhile: the compositor asked. */
static void
test_leaves_a_screen_that_came_right (void)
{
  Kernel *kernel = kernel_new ((Port) { .name = "card1-HDMI-A-1", .plugged = true, .answers = 1.6 }, NONE);
  const ScreensKernel side = { list, forced, let_go, tell, wait_for, hold, gave_up, give_up, was_used, note_used, kernel };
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
  const ScreensKernel side = { list, forced, let_go, tell_moody, wait_for, hold, gave_up, give_up, was_used, note_used, moody };
  g_assert_true (screens_run (&side));
  int gone = 0;
  for (const char *at = moody->events->str; (at = strstr (at, "gone")) != NULL; at++)
    gone++;
  g_assert_cmpint (gone, ==, 3);
  g_assert_true (moody->ports[0].connected);
  finish (moody);
}

/* Plugged in, and the compositor looked before the kernel had its resolutions:
 * nothing is on. Seen on the owner's Pi on 2026-12-30. */
static void
test_a_screen_that_nobody_uses (void)
{
  Kernel *kernel = kernel_new ((Port) { .name = "card1-HDMI-A-1", .plugged = true, .missed = 1 },
                               (Port) { .name = "card1-HDMI-A-2" });
  g_assert_true (run (kernel));
  g_assert_cmpstr (kernel->events->str, ==, "gone card1-HDMI-A-1 at 5, back card1-HDMI-A-1 at 6");
  g_assert_true (kernel->ports[0].used);
  g_assert_false (kernel->gave_up);
  finish (kernel);
}

/* It was in use and was turned off since, as when the desktop rests: a word
 * from the monitor does not wake it. Pulled out and in, it counts again. */
static void
test_a_screen_that_was_turned_off (void)
{
  Kernel *kernel = kernel_new ((Port) { .name = "card1-HDMI-A-1", .plugged = true }, NONE);
  Port *port = &kernel->ports[0];
  g_assert_true (run (kernel));
  g_assert_true (port->noted);
  port->used = false;
  g_assert_true (run (kernel));
  g_assert_cmpstr (kernel->events->str, ==, "");
  g_assert_cmpfloat (kernel->now, ==, 0);

  port->plugged = port->connected = port->details = false;
  g_assert_true (run (kernel));
  g_assert_false (port->noted);
  port->plugged = port->connected = port->details = true;
  port->missed = 0;
  g_assert_true (run (kernel));
  g_assert_cmpstr (kernel->events->str, ==, "gone card1-HDMI-A-1 at 5, back card1-HDMI-A-1 at 6");
  g_assert_true (port->used && port->noted);
  finish (kernel);
}

/* In use before it had answered: that it is set up again starts it afresh. */
static void
test_set_up_again_and_missed (void)
{
  Kernel *kernel = kernel_new ((Port) { .name = "card1-HDMI-A-1", .plugged = true, .answers = 1.6 }, NONE);
  kernel->ports[0].missed = 1;
  g_assert_true (run (kernel));
  g_assert_cmpstr (kernel->events->str, ==,
                   "gone card1-HDMI-A-1 at 2, back card1-HDMI-A-1 at 3, "
                   "gone card1-HDMI-A-1 at 8, back card1-HDMI-A-1 at 9");
  g_assert_true (kernel->ports[0].used);
  finish (kernel);
}

/* Someone turned it off in Settings and has the other. */
static void
test_one_of_two_is_enough (void)
{
  Kernel *kernel = kernel_new ((Port) { .name = "card1-HDMI-A-1", .plugged = true, .missed = 1 },
                               (Port) { .name = "card1-HDMI-A-2", .plugged = true });
  g_assert_true (run (kernel));
  g_assert_cmpstr (kernel->events->str, ==, "");
  g_assert_cmpfloat (kernel->now, ==, 0);
  finish (kernel);
}

/* Nothing wants it: three times, and udev, which hears of each, does not
 * start it all over. */
static void
test_gives_up_a_screen_that_nobody_uses (void)
{
  Kernel *kernel = kernel_new ((Port) { .name = "card1-HDMI-A-1", .plugged = true, .missed = 100 }, NONE);
  g_assert_true (run (kernel));
  g_assert_cmpstr (kernel->events->str, ==,
                   "gone card1-HDMI-A-1 at 5, back card1-HDMI-A-1 at 6, gone card1-HDMI-A-1 at 11, "
                   "back card1-HDMI-A-1 at 12, gone card1-HDMI-A-1 at 17, back card1-HDMI-A-1 at 18");
  g_assert_true (kernel->gave_up && kernel->ports[0].connected);
  double then = kernel->now;
  g_assert_true (run (kernel));
  g_assert_cmpfloat (kernel->now, ==, then);
  /* Pulled out, it counts from the start again. */
  kernel->ports[0].plugged = kernel->ports[0].connected = kernel->ports[0].details = false;
  g_assert_true (run (kernel));
  g_assert_false (kernel->gave_up);
  finish (kernel);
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
  g_autofree char *off = g_build_filename (folder, "card2-HDMI-A-3", "enabled", NULL);
  write_file (off, "disabled\n");
  g_autofree char *on = g_build_filename (folder, "card10-HDMI-A-4", "enabled", NULL);
  write_file (on, "enabled\n");
  g_autofree char *version = g_build_filename (folder, "version", NULL);
  write_file (version, "drm 1.1.0 20060810\n");

  ScreensPort ports[SCREENS_PORTS];
  size_t n = screens_list (folder, ports);
  g_assert_cmpuint (n, ==, 4);
  g_autoptr (GString) found = g_string_new (NULL);
  static const char *const names[] = { "card1-HDMI-A-1", "card1-HDMI-A-2", "card2-HDMI-A-3", "card10-HDMI-A-4" };
  for (size_t i = 0; i < G_N_ELEMENTS (names); i++)
    for (size_t j = 0; j < n; j++)
      if (strcmp (ports[j].name, names[i]) == 0)
        g_string_append_printf (found, "%zu:%s%s%s ", i + 1, ports[j].connected ? "connected" : "",
                                ports[j].answered ? ",answered" : "", ports[j].used ? ",used" : "");
  g_assert_cmpstr (found->str, ==, "1:connected,used 2: 3:connected,answered 4:connected,used ");

  g_assert_true (screens_tell (folder, "card1-HDMI-A-1", "detect"));
  g_autofree char *status = g_build_filename (folder, "card1-HDMI-A-1", "status", NULL);
  g_autofree char *written = read_file (status);
  g_assert_cmpstr (written, ==, "detect");
  g_assert_false (screens_tell (folder, "card1-HDMI-A-9", "detect"));
  /* It makes no files of its own. */
  g_autofree char *other = g_build_filename (folder, "card1-HDMI-A-9", NULL);
  g_assert_false (g_file_test (other, G_FILE_TEST_EXISTS));
  g_assert_cmpuint (screens_list ("/nonexistent", ports), ==, 0);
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
  g_test_add_func ("/screens/lets-go", test_lets_a_forced_port_go);
  g_test_add_func ("/screens/nothing-plugged-in", test_a_forced_port_with_nothing_plugged_in);
  g_test_add_func ("/screens/waits-for-any", test_a_forced_port_waits_for_any_screen);
  g_test_add_func ("/screens/was-let-go", test_a_port_that_was_let_go);
  g_test_add_func ("/screens/came-right", test_leaves_a_screen_that_came_right);
  g_test_add_func ("/screens/only-the-silent-one", test_only_the_silent_one);
  g_test_add_func ("/screens/three-times", test_set_up_three_times_at_most);
  g_test_add_func ("/screens/nobody-uses-it", test_a_screen_that_nobody_uses);
  g_test_add_func ("/screens/turned-off", test_a_screen_that_was_turned_off);
  g_test_add_func ("/screens/set-up-again-and-missed", test_set_up_again_and_missed);
  g_test_add_func ("/screens/one-of-two", test_one_of_two_is_enough);
  g_test_add_func ("/screens/gives-up", test_gives_up_a_screen_that_nobody_uses);
  g_test_add_func ("/screens/refused", test_the_kernel_refuses);
  g_test_add_func ("/screens/files", test_files);
  g_test_add_func ("/screens/forced", test_forced);
  return g_test_run ();
}
