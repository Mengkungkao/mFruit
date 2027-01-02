/* mfruitos-passcode: what PAM runs at the login screen, as root, for the
 * person in $PAM_USER (pam_exec, in /etc/pam.d/mfruitos-login):
 *
 *   has     whether they have a passcode that can be used now
 *   check   whether what PAM hands over on the standard input is it
 *   refuse  whether that may not be checked as their password now, because it
 *           was wrong too often; if it may, it is counted
 *   renew   their password was right: the wrong tries are forgotten
 *
 * It ends with 0 for yes, and says nothing otherwise. Without it, or when it
 * fails, nobody is refused: PAM goes on to the password.
 *
 * mfruitos-waits.service runs it too:
 *
 *   waits   takes the waits away that are over, and ends after the last one */

#include "passcode.h"

#include <pwd.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* The tests have folders of their own; PAM gives no such variables. */
#define FOLDER_VARIABLE "MFRUITOS_PASSCODE_FOLDER"
#define MEMORY_VARIABLE "MFRUITOS_PASSCODE_MEMORY"
/* How often it looks for another wait meanwhile, in seconds. */
#define LOOK_AGAIN 30

static const char *
variable_or (const char *name, const char *otherwise)
{
  const char *value = g_getenv (name);
  return value != NULL && *value != '\0' ? value : otherwise;
}

static int
serve_waits (SystemTries *tries)
{
  gint64 next;
  while (system_tries_init (tries, tries->folder, tries->memory), (next = system_tries_serve (tries)) >= 0)
    /* One that is over and still there cannot be taken away now. */
    sleep (next == 0 ? LOOK_AGAIN : (guint) MIN (next, LOOK_AGAIN));
  return 0;
}

int
main (int argc, char **argv)
{
  if (argc == 2 && g_str_equal (argv[1], "--version"))
    {
      g_print ("mfruitos-passcode %s\n", SYSTEM_VERSION);
      return 0;
    }
  SystemTries tries;
  system_tries_init (&tries, variable_or (FOLDER_VARIABLE, SYSTEM_TRIES_FOLDER),
                     variable_or (MEMORY_VARIABLE, SYSTEM_TRIES_MEMORY));
  if (argc == 2 && g_str_equal (argv[1], "waits"))
    return serve_waits (&tries);

  const char *user = g_getenv ("PAM_USER");
  if (argc != 2 || user == NULL)
    {
      g_printerr ("mfruitos-passcode: PAM runs it, with has, check, refuse or renew\n");
      return 2;
    }
  const struct passwd *person = getpwnam (user);
  if (person == NULL || person->pw_uid == 0)
    return 1;
  guint uid = person->pw_uid;

  if (g_str_equal (argv[1], "has"))
    return system_passcode_usable (tries.folder, user, uid)
           && system_tries_left (&tries, uid, SYSTEM_TRIES_PASSCODE) == 0 ? 0 : 1;
  if (g_str_equal (argv[1], "renew"))
    return system_password_was_right (&tries, uid, NULL) ? 0 : 1;
  gboolean refuse = g_str_equal (argv[1], "refuse");
  if (!refuse && !g_str_equal (argv[1], "check"))
    return 2;

  /* It ends with a zero byte. PAM hands over 512 at most. */
  char typed[1024] = { 0 };
  gsize length = 0;
  gssize got;
  while (length < sizeof typed - 1 && (got = read (STDIN_FILENO, typed + length, sizeof typed - 1 - length)) > 0)
    length += (gsize) got;
  g_autoptr (GError) error = NULL;
  gboolean yes;
  if (refuse)
    {
      gboolean may;
      system_password_try (&tries, uid, typed, &may, &error);
      yes = !may;
    }
  else
    {
      SystemPasscodeAnswer answer = SYSTEM_PASSCODE_WRONG;
      yes = system_passcode_valid (typed) && system_passcode_check (&tries, user, uid, typed, &answer, &error)
            && answer == SYSTEM_PASSCODE_RIGHT;
    }
  explicit_bzero (typed, sizeof typed);
  if (error != NULL)
    g_printerr ("mfruitos-passcode: %s\n", error->message);
  return yes ? 0 : 1;
}
