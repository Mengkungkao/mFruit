#include "panel.h"

#include <string.h>

#define OPTION "^video=DSI-[0-9]+:panel_orientation=(left_side_up|upside_down|right_side_up|normal)$"

static const struct {
  const char *degrees;
  const char *orientation;
} ROTATIONS[] = {
  { "0", "normal" },
  { "90", "left_side_up" },
  { "180", "upside_down" },
  { "270", "right_side_up" },
};

static const char *
orientation_of (const char *degrees)
{
  for (gsize i = 0; i < G_N_ELEMENTS (ROTATIONS); i++)
    if (g_str_equal (ROTATIONS[i].degrees, degrees))
      return ROTATIONS[i].orientation;
  return NULL;
}

gboolean
system_panel_rotation_valid (const char *text)
{
  return orientation_of (text) != NULL;
}

/* The orientation that word sets, or NULL when it is not this option. */
static char *
orientation_in (const char *word)
{
  g_autoptr (GRegex) option = g_regex_new (OPTION, G_REGEX_DOLLAR_ENDONLY, G_REGEX_MATCH_DEFAULT, NULL);
  g_autoptr (GMatchInfo) match = NULL;
  return g_regex_match (option, word, G_REGEX_MATCH_DEFAULT, &match) ? g_match_info_fetch (match, 1) : NULL;
}

char *
system_panel_line (const char *line, const char *panel, const char *rotation)
{
  g_autoptr (GString) out = g_string_new (NULL);
  /* The spaces between the others stay as they are. */
  for (const char *c = line; *c != '\0';)
    {
      gsize blank = strspn (c, " \t"), length = strcspn (c + blank, " \t");
      g_autofree char *word = g_strndup (c + blank, length);
      g_autofree char *ours = orientation_in (word);
      if (ours == NULL)
        g_string_append_len (out, c, blank + length);
      c += blank + length;
    }
  if (!g_str_equal (rotation, "0"))
    g_string_append_printf (out, "%svideo=%s:panel_orientation=%s", out->len > 0 && out->str[out->len - 1] != ' ' ? " " : "",
                            panel, orientation_of (rotation));
  return g_string_free (g_steal_pointer (&out), FALSE);
}

/* The first line of cmdline.txt, the only one the firmware reads, and what
 * comes after it. */
static gboolean
read_line (const SystemConfig *config, char **line, char **rest, GError **error)
{
  g_autofree char *text = NULL;
  g_autoptr (GError) failed = NULL;
  if (!g_file_get_contents (config->cmdline, &text, NULL, &failed))
    {
      g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "the startup file cannot be read: %s", failed->message);
      return FALSE;
    }
  gsize length = strcspn (text, "\r\n");
  *line = g_strndup (text, length);
  if (rest != NULL)
    *rest = g_strdup (text + length);
  return TRUE;
}

char *
system_panel_read_rotation (const SystemConfig *config, GError **error)
{
  /* Not a Raspberry Pi's startup files: nothing is turned. */
  if (!g_file_test (config->cmdline, G_FILE_TEST_EXISTS))
    return g_strdup ("0");
  g_autofree char *line = NULL;
  if (!read_line (config, &line, NULL, error))
    return NULL;
  const char *degrees = "0";
  g_auto (GStrv) words = g_strsplit_set (line, " \t", -1);
  for (char **word = words; *word != NULL; word++)
    {
      g_autofree char *orientation = orientation_in (*word);
      for (gsize i = 0; orientation != NULL && i < G_N_ELEMENTS (ROTATIONS); i++)
        if (g_str_equal (ROTATIONS[i].orientation, orientation))
          degrees = ROTATIONS[i].degrees;
    }
  return g_strdup (degrees);
}

/* The panel's plug, "DSI-1": the kernel names it card1-DSI-1. */
static char *
find_panel (const SystemConfig *config)
{
  g_autoptr (GDir) dir = g_dir_open (config->drm, 0, NULL);
  const char *name;
  while (dir != NULL && (name = g_dir_read_name (dir)) != NULL)
    {
      const char *plug = strstr (name, "-DSI-");
      if (plug == NULL || !g_str_has_prefix (name, "card") || plug[5] == '\0'
          || strspn (plug + 5, G_CSET_DIGITS) != strlen (plug + 5))
        continue;
      g_autofree char *path = g_build_filename (config->drm, name, "status", NULL);
      g_autofree char *status = NULL;
      if (g_file_get_contents (path, &status, NULL, NULL) && g_str_has_prefix (status, "connected"))
        return g_strdup (plug + 1);
    }
  return NULL;
}

gboolean
system_panel_set_rotation (const SystemConfig *config, const char *rotation, GError **error)
{
  g_autofree char *line = NULL, *rest = NULL;
  if (!read_line (config, &line, &rest, error))
    return FALSE;
  g_autofree char *panel = find_panel (config);
  if (panel == NULL && !g_str_equal (rotation, "0"))
    {
      g_set_error_literal (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "no built-in screen is connected");
      return FALSE;
    }
  g_autofree char *changed = system_panel_line (line, panel != NULL ? panel : "", rotation);
  /* Without its line the computer does not start. */
  if (*line == '\0' || *changed == '\0')
    {
      g_set_error_literal (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "the startup file has no line to change");
      return FALSE;
    }
  g_autofree char *before = g_strconcat (config->cmdline, ".before-rotation", NULL);
  g_autofree char *was = g_strconcat (line, rest, NULL), *now = g_strconcat (changed, rest, NULL);
  const GFileSetContentsFlags safely = G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE;
  g_autoptr (GError) failed = NULL;
  if ((!g_file_test (before, G_FILE_TEST_EXISTS)
       && !g_file_set_contents_full (before, was, -1, safely, 0755, &failed))
      || !g_file_set_contents_full (config->cmdline, now, -1, safely, 0755, &failed))
    {
      g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "the startup file cannot be changed: %s", failed->message);
      return FALSE;
    }
  return TRUE;
}
