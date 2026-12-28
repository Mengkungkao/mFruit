/* The board: its profile, its pins and its memory, from files made for the
 * test. */

#include "board.h"
#include "helpers.h"

#define GIB (G_GUINT64_CONSTANT (1) << 30)

typedef struct {
  char *root;  /* before /proc */
  char *data;  /* the folder with profiles/ */
} Files;

static void
setup (Files *files, gconstpointer data)
{
  files->root = make_tmp ();
  files->data = make_tmp ();
  /* The device tree's strings end with a NUL. */
  write_file (files->root, "proc/device-tree/model", "Example Board 4 Rev 1.5", 24);
  write_file (files->root, "proc/device-tree/compatible", "example,board-4\0example,chip", 29);
  write_file (files->root, "proc/meminfo", "MemTotal:        3886772 kB\nMemFree:  1 kB\n", -1);
  write_file (files->data, "profiles/board-4/board.conf",
              "[Board]\nCompatible=example,other;example,board-4;\n"
              "[Buses]\ni2c=/dev/one;/dev/two;\n"
              "[Header]\n1=3V3;\n2=GPIO17;\n3=GPIO2;SDA;PWM0;\n", -1);
  write_file (files->data, "profiles/chip/board.conf", "[Board]\nCompatible=example,chip;\n", -1);
  write_file (files->data, "profiles/README.md", "not a profile\n", -1);
}

static void
teardown (Files *files, gconstpointer data)
{
  remove_tree (files->root);
  remove_tree (files->data);
  g_free (files->root);
  g_free (files->data);
}

static void
test_profile (Files *files, gconstpointer data)
{
  g_autoptr (HardwareBoard) board = hardware_board_new (files->root, files->data);
  g_assert_cmpstr (board->model, ==, "Example Board 4 Rev 1.5");
  /* The first of the board's names is the closest: not the chip's profile. */
  g_assert_cmpstr (board->profile, ==, "board-4");
  g_assert_cmpuint (board->memory, ==, 4 * GIB);

  g_assert_cmpuint (board->header->len, ==, 3);
  HardwarePin *power = g_ptr_array_index (board->header, 0);
  g_assert_cmpuint (power->number, ==, 1);
  g_assert_cmpstr (power->name, ==, "3V3");
  g_assert_cmpint (power->gpio, ==, -1);
  g_assert_cmpuint (g_strv_length (power->functions), ==, 0);
  HardwarePin *sda = g_ptr_array_index (board->header, 2);
  g_assert_cmpuint (sda->number, ==, 3);
  g_assert_cmpint (sda->gpio, ==, 2);
  g_assert_cmpstr (sda->functions[0], ==, "SDA");
  g_assert_cmpstr (sda->functions[1], ==, "PWM0");
  g_assert_null (sda->functions[2]);

  char **i2c = g_hash_table_lookup (board->buses, "i2c");
  g_assert_cmpstr (i2c[0], ==, "/dev/one");
  g_assert_cmpstr (i2c[1], ==, "/dev/two");
  g_assert_null (i2c[2]);
  g_assert_null (g_hash_table_lookup (board->buses, "spi"));
}

static void
test_a_name_further_on (Files *files, gconstpointer data)
{
  write_file (files->root, "proc/device-tree/compatible", "example,new\0example,chip", 25);
  g_autoptr (HardwareBoard) board = hardware_board_new (files->root, files->data);
  g_assert_cmpstr (board->profile, ==, "chip");
}

static void
test_no_profile (Files *files, gconstpointer data)
{
  write_file (files->root, "proc/device-tree/compatible", "someone,else", 13);
  g_autoptr (HardwareBoard) board = hardware_board_new (files->root, files->data);
  g_assert_cmpstr (board->model, ==, "Example Board 4 Rev 1.5");
  g_assert_cmpstr (board->profile, ==, "");
  g_assert_cmpuint (board->header->len, ==, 0);
  g_assert_cmpuint (g_hash_table_size (board->buses), ==, 0);
}

/* A PC has no device tree, and a broken installation no profiles. */
static void
test_nothing_there (Files *files, gconstpointer data)
{
  g_autofree char *nowhere = g_build_filename (files->root, "nowhere", NULL);
  g_autoptr (HardwareBoard) board = hardware_board_new (nowhere, nowhere);
  g_assert_cmpstr (board->model, ==, "");
  g_assert_cmpstr (board->profile, ==, "");
  g_assert_cmpuint (board->memory, ==, 0);
  g_assert_cmpuint (board->header->len, ==, 0);
}

static void
test_broken_profile (Files *files, gconstpointer data)
{
  /* No key file at all: passed over, with a warning, and the next fits. */
  write_file (files->data, "profiles/board-4/board.conf", "no key file\n", -1);
  g_test_expect_message ("mfruitos-hardware", G_LOG_LEVEL_WARNING, "*board-4/board.conf*");
  g_autoptr (HardwareBoard) board = hardware_board_new (files->root, files->data);
  g_test_assert_expected_messages ();
  g_assert_cmpstr (board->profile, ==, "chip");

  /* A pin with no number, or no name: left out, the others stay in order. */
  write_file (files->data, "profiles/board-4/board.conf",
              "[Board]\nCompatible=example,board-4;\n[Header]\n10=GND;\nten=GPIO1;\n4=\n2=GPIO22;\n", -1);
  g_test_expect_message ("mfruitos-hardware", G_LOG_LEVEL_WARNING, "*'ten'*");
  g_test_expect_message ("mfruitos-hardware", G_LOG_LEVEL_WARNING, "*'4'*");
  g_autoptr (HardwareBoard) second = hardware_board_new (files->root, files->data);
  g_test_assert_expected_messages ();
  g_assert_cmpuint (second->header->len, ==, 2);
  g_assert_cmpuint (((HardwarePin *) g_ptr_array_index (second->header, 0))->number, ==, 2);
  g_assert_cmpuint (((HardwarePin *) g_ptr_array_index (second->header, 1))->number, ==, 10);
}

static void
test_memory (void)
{
  const struct { guint64 kib; guint64 bytes; } SIZES[] = {
    { 0, 0 },
    { 440000, GIB / 2 },
    { 948304, GIB },
    { 1919000, 2 * GIB },
    { 3886772, 4 * GIB },
    { 4194304, 4 * GIB },
    { 8111124, 8 * GIB },
    { 16600000, 16 * GIB },
    { 32400000, 32 * GIB },
  };
  for (guint i = 0; i < G_N_ELEMENTS (SIZES); i++)
    g_assert_cmpuint (hardware_memory_sold (SIZES[i].kib), ==, SIZES[i].bytes);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
#define ADD(name, function) g_test_add (name, Files, NULL, setup, function, teardown)
  ADD ("/board/profile", test_profile);
  ADD ("/board/a-name-further-on", test_a_name_further_on);
  ADD ("/board/no-profile", test_no_profile);
  ADD ("/board/nothing-there", test_nothing_there);
  ADD ("/board/broken-profile", test_broken_profile);
  g_test_add_func ("/board/memory", test_memory);
  return g_test_run ();
}
