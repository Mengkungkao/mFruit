#include "units.h"

#include "desktop.h"

#include <string.h>

char *
core_unit_escape (const char *text)
{
  GString *out = g_string_new (NULL);
  for (gsize i = 0; text[i] != '\0'; i++)
    {
      guchar byte = (guchar) text[i];
      gboolean plain = byte < 128 && (g_ascii_isalnum (byte) || byte == ':' || byte == '_'
                                      || (byte == '.' && i > 0));
      if (plain)
        g_string_append_c (out, (char) byte);
      else
        g_string_append_printf (out, "\\x%02x", byte);
    }
  return g_string_free (out, FALSE);
}

/* text with each <marker>NN (two hex digits) as the byte NN. */
static char *
decode (const char *text, const char *marker)
{
  gsize length = strlen (marker);
  GString *out = g_string_new (NULL);
  for (const char *c = text; *c != '\0'; c++)
    {
      if (strncmp (c, marker, length) == 0 && g_ascii_isxdigit (c[length]) && g_ascii_isxdigit (c[length + 1]))
        {
          g_string_append_c (out, (char) (g_ascii_xdigit_value (c[length]) * 16
                                          + g_ascii_xdigit_value (c[length + 1])));
          c += length + 1;
        }
      else
        g_string_append_c (out, *c);
    }
  g_autofree char *bytes = g_string_free (out, FALSE);
  return g_utf8_make_valid (bytes, -1);
}

char *
core_unit_unescape (const char *text)
{
  return decode (text, "\\x");
}

char *
core_service_name (const char *app_id, const char *random)
{
  g_autofree char *base = core_without_suffix (app_id);
  g_autofree char *escaped = core_unit_escape (base);
  return g_strdup_printf ("app-%s-%s@%s.service", CORE_LAUNCHER, escaped, random);
}

static void
add_candidate (GStrvBuilder *builder, const char *part)
{
  if (*part == '\0')
    return;
  g_autofree char *id = core_unit_unescape (part);
  g_strv_builder_take (builder, core_with_suffix (id));
}

GStrv
core_unit_candidates (const char *unit)
{
  g_autoptr (GStrvBuilder) order = g_strv_builder_new ();
  if (!g_str_has_prefix (unit, "app-"))
    return g_strv_builder_end (order);
  const char *rest = unit + strlen ("app-");
  if (g_str_has_suffix (rest, ".service"))
    {
      g_autofree char *stem = g_strndup (rest, strlen (rest) - strlen (".service"));
      char *at = strchr (stem, '@');
      if (at != NULL)
        *at = '\0';
      g_auto (GStrv) parts = g_strsplit (stem, "-", -1);
      guint n = g_strv_length (parts);
      /* <ID> or <launcher>-<ID> */
      if (n > 0)
        add_candidate (order, parts[n - 1]);
      for (guint i = 0; i + 1 < n; i++)
        add_candidate (order, parts[i]);
    }
  else if (g_str_has_suffix (rest, ".scope"))
    {
      g_autofree char *stem = g_strndup (rest, strlen (rest) - strlen (".scope"));
      g_auto (GStrv) parts = g_strsplit (stem, "-", -1);
      guint n = g_strv_length (parts);
      /* <launcher>-<ID>-<random>; with two parts <ID>-<random> or
       * <launcher>-<ID>, which only the installed apps tell apart. */
      if (n >= 3)
        {
          add_candidate (order, parts[n - 2]);
          for (guint i = 0; i + 2 < n; i++)
            add_candidate (order, parts[i]);
          add_candidate (order, parts[n - 1]);
        }
      else
        for (guint i = 0; i < n; i++)
          add_candidate (order, parts[i]);
    }
  return g_strv_builder_end (order);
}

const char *
core_app_of_unit (const char *unit, GHashTable *known)
{
  g_auto (GStrv) candidates = core_unit_candidates (unit);
  for (char **id = candidates; *id != NULL; id++)
    {
      gpointer stored;
      if (g_hash_table_lookup_extended (known, *id, &stored, NULL))
        return stored;
    }
  return NULL;
}

char *
core_unit_of_path (const char *path)
{
  const char *slash = strrchr (path, '/');
  return decode (slash == NULL ? path : slash + 1, "_");
}
