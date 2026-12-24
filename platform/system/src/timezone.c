#include "timezone.h"

#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define UTC "Etc/UTC"

/* The name in a path into the zoneinfo folder: "Europe/London" in
 * "/usr/share/zoneinfo/Europe/London" or "../usr/share/zoneinfo/...". */
static char *
zone_in_path (const char *path)
{
  const char *found = NULL;
  for (const char *at = strstr (path, "zoneinfo/"); at != NULL; at = strstr (at + 1, "zoneinfo/"))
    if (at == path || at[-1] == '/')
      {
        found = at + strlen ("zoneinfo/");
        break;
      }
  if (found == NULL)
    return NULL;
  if (g_str_has_prefix (found, "posix/"))
    found += strlen ("posix/");
  return *found != '\0' ? g_strdup (found) : NULL;
}

char *
system_timezone_read (const SystemConfig *config)
{
  g_autofree char *target = g_file_read_link (config->localtime, NULL);
  if (target != NULL)
    {
      char *zone = zone_in_path (target);
      if (zone != NULL)
        return zone;
    }
  g_autofree char *text = NULL;
  if (g_file_get_contents (config->timezone, &text, NULL, NULL))
    {
      char *end = strchr (text, '\n');
      if (end != NULL)
        *end = '\0';
      g_strstrip (text);
      if (*text != '\0')
        return g_steal_pointer (&text);
    }
  return g_strdup (UTC);
}

static gboolean
name_part_valid (const char *part)
{
  if (*part == '\0')
    return FALSE;
  for (const char *c = part; *c != '\0'; c++)
    if (!g_ascii_isalnum (*c) && *c != '_' && *c != '-' && *c != '+')
      return FALSE;
  return TRUE;
}

gboolean
system_timezone_valid (const SystemConfig *config, const char *name)
{
  if (*name == '\0' || strlen (name) > 200)
    return FALSE;
  g_auto (GStrv) parts = g_strsplit (name, "/", -1);
  for (char **part = parts; *part != NULL; part++)
    if (!name_part_valid (*part))
      return FALSE;
  if (g_str_equal (parts[0], "posix") || g_str_equal (parts[0], "right"))
    return FALSE;

  /* A file of its own, which starts as every compiled time zone does. */
  g_autofree char *path = g_build_filename (config->zoneinfo, name, NULL);
  int fd = open (path, O_RDONLY | O_CLOEXEC | O_NOCTTY | O_NONBLOCK);
  if (fd < 0)
    return FALSE;
  struct stat info;
  char magic[4];
  gboolean zone = fstat (fd, &info) == 0 && S_ISREG (info.st_mode) && read (fd, magic, 4) == 4
                  && memcmp (magic, "TZif", 4) == 0;
  close (fd);
  return zone;
}

static int
compare_names (gconstpointer a, gconstpointer b)
{
  return strcmp (*(const char * const *) a, *(const char * const *) b);
}

GStrv
system_timezones (const SystemConfig *config, GError **error)
{
  g_autofree char *path = g_build_filename (config->zoneinfo, "zone1970.tab", NULL);
  g_autofree char *text = NULL;
  if (!g_file_get_contents (path, &text, NULL, error))
    return NULL;
  /* Lines of country codes, coordinates, the zone and maybe a comment,
   * separated by tabs; # starts a comment line. */
  g_autoptr (GPtrArray) zones = g_ptr_array_new_with_free_func (g_free);
  g_ptr_array_add (zones, g_strdup (UTC));
  g_auto (GStrv) lines = g_strsplit (text, "\n", -1);
  for (char **line = lines; *line != NULL; line++)
    {
      if (**line == '#' || **line == '\0')
        continue;
      g_auto (GStrv) fields = g_strsplit (*line, "\t", 4);
      if (g_strv_length (fields) >= 3 && *fields[2] != '\0' && !g_str_equal (fields[2], UTC))
        g_ptr_array_add (zones, g_strdup (fields[2]));
    }
  g_ptr_array_sort (zones, compare_names);
  g_ptr_array_add (zones, NULL);
  return (GStrv) g_ptr_array_free (g_steal_pointer (&zones), FALSE);
}
