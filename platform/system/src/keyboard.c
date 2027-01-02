#include "keyboard.h"

#include "raspi.h"

#include <string.h>

/* setupcon takes a second or two on a Raspberry Pi 4. */
#define SETUPCON_SECONDS 60

/* The value of a line NAME=value or NAME="value", or NULL for another line. */
static char *
value_in (const char *line, const char *name)
{
  while (g_ascii_isspace (*line))
    line++;
  gsize length = strlen (name);
  if (strncmp (line, name, length) != 0 || line[length] != '=')
    return NULL;
  char *value = g_strstrip (g_strdup (line + length + 1));
  gsize size = strlen (value);
  if (size >= 2 && (value[0] == '"' || value[0] == '\'') && value[size - 1] == value[0])
    {
      value[size - 1] = '\0';
      memmove (value, value + 1, size - 1);
    }
  return value;
}

/* The first of a list with commas, of the last line that says NAME, as the
 * shell reads the file. */
static char *
first_of (const char *text, const char *name)
{
  g_auto (GStrv) lines = g_strsplit (text, "\n", -1);
  char *found = NULL;
  for (char **line = lines; *line != NULL; line++)
    {
      char *value = value_in (*line, name);
      if (value == NULL)
        continue;
      g_free (found);
      found = value;
    }
  if (found != NULL)
    found[strcspn (found, ",")] = '\0';
  return found != NULL ? g_strstrip (found) : g_strdup ("");
}

/* The text; "" when there is no such file. */
static char *
read_text (const SystemConfig *config, GError **error)
{
  char *text = NULL;
  g_autoptr (GError) failed = NULL;
  if (g_file_get_contents (config->keyboard, &text, NULL, &failed))
    return text;
  if (g_error_matches (failed, G_FILE_ERROR, G_FILE_ERROR_NOENT))
    return g_strdup ("");
  g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "the keyboard's file cannot be read: %s", failed->message);
  return NULL;
}

char *
system_keyboard_read (const SystemConfig *config, GError **error)
{
  g_autofree char *text = read_text (config, error);
  if (text == NULL)
    return NULL;
  g_autofree char *layout = first_of (text, "XKBLAYOUT"), *variant = first_of (text, "XKBVARIANT");
  if (*layout == '\0')
    return g_strdup ("us");
  return *variant == '\0' ? g_strdup (layout) : g_strconcat (layout, "+", variant, NULL);
}

static gboolean
name_valid (const char *name)
{
  if (*name == '\0')
    return FALSE;
  for (const char *c = name; *c != '\0'; c++)
    if (!g_ascii_isalnum (*c) && *c != '_' && *c != '-')
      return FALSE;
  return TRUE;
}

/* "! layout" has lines "  au   English (Australian)", "! variant" has
 * "  dvorak   us: English (Dvorak)". */
gboolean
system_keyboard_valid (const SystemConfig *config, const char *layout)
{
  g_auto (GStrv) parts = g_strsplit (layout, "+", 2);
  if (parts[0] == NULL || !name_valid (parts[0]) || (parts[1] != NULL && !name_valid (parts[1])))
    return FALSE;
  const char *section = parts[1] != NULL ? "variant" : "layout", *name = parts[1] != NULL ? parts[1] : parts[0];
  g_autofree char *of = g_strconcat (parts[0], ":", NULL);

  g_autofree char *text = NULL;
  if (!g_file_get_contents (config->layouts, &text, NULL, NULL))
    return FALSE;
  g_auto (GStrv) lines = g_strsplit (text, "\n", -1);
  gboolean here = FALSE;
  for (char **line = lines; *line != NULL; line++)
    {
      char *words = g_strstrip (*line);
      if (*words == '!')
        {
          here = g_str_equal (g_strstrip (words + 1), section);
          continue;
        }
      gsize length = strcspn (words, " \t");
      if (!here || length != strlen (name) || strncmp (words, name, length) != 0)
        continue;
      if (parts[1] == NULL || g_str_has_prefix (g_strchug (words + length), of))
        return TRUE;
    }
  return FALSE;
}

char *
system_keyboard_text (const char *text, const char *layout)
{
  g_auto (GStrv) parts = g_strsplit (layout, "+", 2);
  const char *names[] = { "XKBLAYOUT", "XKBVARIANT" };
  const char *values[] = { parts[0], parts[1] != NULL ? parts[1] : "" };
  gboolean there[] = { FALSE, FALSE };
  GString *out = g_string_new (NULL);
  g_auto (GStrv) lines = g_strsplit (text, "\n", -1);
  for (char **line = lines; *line != NULL; line++)
    {
      /* What follows the last line break is no line. */
      if (line[1] == NULL && **line == '\0')
        break;
      gboolean changed = FALSE;
      for (gsize i = 0; i < G_N_ELEMENTS (names); i++)
        {
          g_autofree char *value = value_in (*line, names[i]);
          if (value == NULL)
            continue;
          g_string_append_printf (out, "%s=\"%s\"\n", names[i], values[i]);
          there[i] = changed = TRUE;
        }
      if (!changed)
        g_string_append_printf (out, "%s\n", *line);
    }
  for (gsize i = 0; i < G_N_ELEMENTS (names); i++)
    if (!there[i])
      g_string_append_printf (out, "%s=\"%s\"\n", names[i], values[i]);
  return g_string_free (out, FALSE);
}

gboolean
system_keyboard_set (const SystemConfig *config, const char *layout, GError **error)
{
  g_autofree char *was = read_text (config, error);
  if (was == NULL)
    return FALSE;
  g_autofree char *now = system_keyboard_text (was, layout);
  g_autoptr (GError) failed = NULL;
  if (!g_file_set_contents_full (config->keyboard, now, -1,
                                 G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, 0644, &failed))
    {
      g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "the keyboard's file cannot be changed: %s",
                   failed->message);
      return FALSE;
    }

  /* The console's: the layout has changed without it. */
  const char *const argv[] = { config->setupcon, "--save-only", "-k", NULL };
  g_autofree char *out = NULL, *errors = NULL;
  int status = 0;
  if (!system_run (argv, "setupcon", config->environ, SETUPCON_SECONDS, &status, &out, &errors, &failed))
    g_message ("the console keeps its keyboard layout: %s", failed->message);
  else if (status != 0)
    g_message ("the console keeps its keyboard layout: setupcon ended with %d: %s", status, g_strstrip (errors));
  return TRUE;
}
