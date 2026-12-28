#include "board.h"

#include <string.h>

#define MIB (G_GUINT64_CONSTANT (1) << 20)

static void
pin_free (gpointer data)
{
  HardwarePin *pin = data;
  g_free (pin->name);
  g_strfreev (pin->functions);
  g_free (pin);
}

/* A device tree property of strings, each ended by a NUL. */
static GStrv
device_tree_strings (const char *root, const char *name)
{
  g_autofree char *path = g_strconcat (root, "/proc/device-tree/", name, NULL);
  g_autofree char *data = NULL;
  gsize length = 0;
  g_autoptr (GStrvBuilder) strings = g_strv_builder_new ();
  if (g_file_get_contents (path, &data, &length, NULL))
    for (const char *s = data; s < data + length && *s != '\0'; s += strlen (s) + 1)
      g_strv_builder_take (strings, g_utf8_make_valid (s, -1));
  return g_strv_builder_end (strings);
}

static guint64
up (guint64 value, guint64 step)
{
  return (value + step - 1) / step * step;
}

guint64
hardware_memory_sold (guint64 kib)
{
  const guint64 mib = up (kib, 1024) / 1024;
  if (up (mib, 256) < 1024)
    return up (mib, 256) * MIB;
  const guint64 gib = up (mib, 1024) / 1024;
  return (gib > 16 ? up (gib, 4) : gib) * 1024 * MIB;
}

static guint64
read_memory (const char *root)
{
  g_autofree char *path = g_strconcat (root, "/proc/meminfo", NULL);
  g_autofree char *text = NULL;
  if (!g_file_get_contents (path, &text, NULL, NULL))
    return 0;
  const char *total = g_str_has_prefix (text, "MemTotal:") ? text : strstr (text, "\nMemTotal:");
  return total != NULL ? hardware_memory_sold (g_ascii_strtoull (strchr (total, ':') + 1, NULL, 10)) : 0;
}

/* The profile of the board with these names, whose first is the closest: its
 * folder's name, and its file read into keys. NULL when there is none. */
static char *
find_profile (const char *data, const char * const *compatible, GKeyFile *keys)
{
  g_autofree char *profiles = g_build_filename (data, "profiles", NULL);
  g_autoptr (GDir) dir = g_dir_open (profiles, 0, NULL);
  g_autofree char *best = NULL;
  guint best_place = G_MAXUINT;
  const char *name;
  while (dir != NULL && (name = g_dir_read_name (dir)) != NULL)
    {
      g_autofree char *path = g_build_filename (profiles, name, "board.conf", NULL);
      if (!g_file_test (path, G_FILE_TEST_EXISTS))
        continue;
      g_autoptr (GKeyFile) file = g_key_file_new ();
      g_autoptr (GError) error = NULL;
      if (!g_key_file_load_from_file (file, path, G_KEY_FILE_NONE, &error))
        {
          g_warning ("cannot read %s: %s", path, error->message);
          continue;
        }
      g_auto (GStrv) names = g_key_file_get_string_list (file, "Board", "Compatible", NULL, NULL);
      for (guint i = 0; names != NULL && i < best_place && compatible[i] != NULL; i++)
        if (g_strv_contains ((const char * const *) names, compatible[i]))
          {
            best_place = i;
            g_free (best);
            best = g_steal_pointer (&path);
            break;
          }
    }
  if (best == NULL || !g_key_file_load_from_file (keys, best, G_KEY_FILE_NONE, NULL))
    return NULL;
  g_autofree char *folder = g_path_get_dirname (best);
  return g_path_get_basename (folder);
}

static int
by_number (gconstpointer a, gconstpointer b)
{
  const HardwarePin *first = a, *second = b;
  return first->number < second->number ? -1 : first->number > second->number;
}

static void
read_header (HardwareBoard *board, GKeyFile *keys)
{
  g_auto (GStrv) numbers = g_key_file_get_keys (keys, "Header", NULL, NULL);
  for (char **key = numbers; key != NULL && *key != NULL; key++)
    {
      guint64 number;
      g_auto (GStrv) names = g_key_file_get_string_list (keys, "Header", *key, NULL, NULL);
      if (!g_ascii_string_to_unsigned (*key, 10, 1, G_MAXUINT, &number, NULL) || names == NULL || names[0] == NULL)
        {
          g_warning ("the profile %s: '%s' under [Header] is no pin with a name", board->profile, *key);
          continue;
        }
      guint64 gpio;
      HardwarePin *pin = g_new0 (HardwarePin, 1);
      pin->number = number;
      pin->name = g_strdup (names[0]);
      pin->gpio = g_str_has_prefix (pin->name, "GPIO")
                      && g_ascii_string_to_unsigned (pin->name + strlen ("GPIO"), 10, 0, G_MAXINT, &gpio, NULL)
                    ? (int) gpio
                    : -1;
      pin->functions = g_strdupv (names + 1);
      g_ptr_array_add (board->header, pin);
    }
  g_ptr_array_sort_values (board->header, by_number);
}

HardwareBoard *
hardware_board_new (const char *root, const char *data)
{
  HardwareBoard *board = g_new0 (HardwareBoard, 1);
  board->root = g_strdup (root);
  board->header = g_ptr_array_new_with_free_func (pin_free);
  board->buses = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, (GDestroyNotify) g_strfreev);
  board->memory = read_memory (root);
  g_auto (GStrv) model = device_tree_strings (root, "model");
  board->model = g_strdup (model[0] != NULL ? model[0] : "");

  g_auto (GStrv) compatible = device_tree_strings (root, "compatible");
  g_autoptr (GKeyFile) keys = g_key_file_new ();
  board->profile = find_profile (data, (const char * const *) compatible, keys);
  if (board->profile == NULL)
    {
      board->profile = g_strdup ("");
      return board;
    }
  read_header (board, keys);
  g_auto (GStrv) buses = g_key_file_get_keys (keys, "Buses", NULL, NULL);
  for (char **bus = buses; bus != NULL && *bus != NULL; bus++)
    g_hash_table_insert (board->buses, g_strdup (*bus), g_key_file_get_string_list (keys, "Buses", *bus, NULL, NULL));
  return board;
}

void
hardware_board_free (HardwareBoard *board)
{
  g_free (board->root);
  g_free (board->model);
  g_free (board->profile);
  g_ptr_array_unref (board->header);
  g_hash_table_unref (board->buses);
  g_free (board);
}

GStrv
hardware_board_nodes (HardwareBoard *board, const char *bus)
{
  g_autoptr (GStrvBuilder) there = g_strv_builder_new ();
  char **nodes = g_hash_table_lookup (board->buses, bus);
  for (; nodes != NULL && *nodes != NULL; nodes++)
    {
      g_autofree char *path = g_strconcat (board->root, *nodes, NULL);
      if (g_file_test (path, G_FILE_TEST_EXISTS))
        g_strv_builder_add (there, *nodes);
    }
  return g_strv_builder_end (there);
}
