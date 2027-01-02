#include "boot.h"

#include "raspi.h"

#include <pwd.h>
#include <stdio.h>
#include <string.h>

#define MANAGER "org.freedesktop.systemd1.Manager"
#define TIMEOUT_MS 60000

/* The people the login screen lists. */
#define UID_FIRST 1000
#define UID_LAST 60000

/* The default target ------------------------------------------------------------ */

const char *
system_boot_of_target (const char *target)
{
  if (g_str_equal (target, "graphical.target") || g_str_equal (target, "runlevel5.target"))
    return "desktop";
  for (const char * const *name = (const char * const[]) { "multi-user.target", "runlevel2.target",
                                                           "runlevel3.target", "runlevel4.target", NULL };
       *name != NULL; name++)
    if (g_str_equal (target, *name))
      return "console";
  return NULL;
}

static GVariant *
ask (const SystemConfig *config, const char *method, GVariant *parameters, const GVariantType *type, GError **error)
{
  g_autoptr (GVariant) given = parameters != NULL ? g_variant_ref_sink (parameters) : NULL;
  if (config->bus == NULL)
    {
      g_set_error_literal (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "not on the system bus");
      return NULL;
    }
  g_autoptr (GError) failed = NULL;
  GVariant *answer = g_dbus_connection_call_sync (config->bus, SYSTEM_SYSTEMD, "/org/freedesktop/systemd1", MANAGER,
                                                  method, given, type, G_DBUS_CALL_FLAGS_NONE, TIMEOUT_MS, NULL,
                                                  &failed);
  if (answer == NULL)
    {
      g_dbus_error_strip_remote_error (failed);
      g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "systemd refused: %s", failed->message);
    }
  return answer;
}

const char *
system_boot_read_to (const SystemConfig *config, GError **error)
{
  g_autoptr (GVariant) answer = ask (config, "GetDefaultTarget", NULL, G_VARIANT_TYPE ("(s)"), error);
  if (answer == NULL)
    return NULL;
  const char *target;
  g_variant_get (answer, "(&s)", &target);
  const char *to = system_boot_of_target (target);
  if (to == NULL)
    g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED,
                 "the computer starts to %s, neither the desktop nor the console", target);
  return to;
}

gboolean
system_boot_set_to (const SystemConfig *config, const char *to, GError **error)
{
  const char *target = g_str_equal (to, "desktop") ? "graphical.target" : "multi-user.target";
  /* force: in place of the link there is. */
  g_autoptr (GVariant) answer = ask (config, "SetDefaultTarget", g_variant_new ("(sb)", target, TRUE),
                                     G_VARIANT_TYPE ("(a(sss))"), error);
  return answer != NULL;
}

/* Automatic login ------------------------------------------------------------------ */

gboolean
system_boot_logs_in (const struct passwd *person)
{
  return person->pw_uid >= UID_FIRST && person->pw_uid <= UID_LAST && *person->pw_shell != '\0'
         && !g_str_has_suffix (person->pw_shell, "/nologin") && !g_str_has_suffix (person->pw_shell, "/false");
}

gboolean
system_boot_person (const SystemConfig *config, const char *name)
{
  /* The name goes into a unit file and into greetd's configuration. */
  if (*name == '\0' || *name == '-' || strspn (name, G_CSET_A_2_Z G_CSET_a_2_z G_CSET_DIGITS "._-") != strlen (name))
    return FALSE;
  FILE *file = fopen (config->passwd, "re");
  if (file == NULL)
    return FALSE;
  gboolean found = FALSE;
  char buffer[4096];
  struct passwd entry, *person;
  while (!found && fgetpwent_r (file, &entry, buffer, sizeof buffer, &person) == 0)
    found = g_str_equal (person->pw_name, name) && system_boot_logs_in (person);
  fclose (file);
  return found;
}

char *
system_boot_read_autologin (const SystemConfig *config)
{
  g_autofree char *text = NULL;
  if (!g_file_get_contents (config->autologin, &text, NULL, NULL))
    return g_strdup ("");
  /* The command in force is the last one: an empty ExecStart= takes the
   * ones before it back. */
  g_auto (GStrv) lines = g_strsplit (text, "\n", -1);
  g_autofree char *user = g_strdup ("");
  for (char **line = lines; *line != NULL; line++)
    {
      const char *command = g_strstrip (*line);
      if (!g_str_has_prefix (command, "ExecStart="))
        continue;
      g_autoptr (GRegex) option = g_regex_new ("\\s--autologin[ =]+(\\S+)", G_REGEX_DEFAULT, G_REGEX_MATCH_DEFAULT, NULL);
      g_autoptr (GMatchInfo) match = NULL;
      gboolean found = g_regex_match (option, command, G_REGEX_MATCH_DEFAULT, &match);
      g_free (user);
      user = found ? g_match_info_fetch (match, 1) : g_strdup ("");
    }
  return g_steal_pointer (&user);
}

gboolean
system_boot_set_autologin (const SystemConfig *config, const char *user, GError **error)
{
  /* raspi-config logs in the person it runs for, and does nothing when it
   * does not know who that is: to turn it off, that is who it was. */
  g_autofree char *was = system_boot_read_autologin (config);
  gboolean on = *user != '\0';
  SystemCaller person = { 0, 0, on ? (char *) user : was };
  if (!on && *was == '\0')
    return TRUE;
  const char *const args[] = { "do_autologin", on ? "1" : "0", NULL };
  return system_raspi_run (config, &person, args, NULL, NULL, error);
}
