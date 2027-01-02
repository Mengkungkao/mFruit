/* mfruitos-passcode: what PAM runs at the login screen, as root, for the
 * person in $PAM_USER (pam_exec, in /etc/pam.d/mfruitos-login):
 *
 *   has     whether they have a passcode that can be used now
 *   check   whether what PAM hands over on the standard input is it
 *   renew   their password was right: the wrong tries are forgotten
 *
 * It ends with 0 for yes, and says nothing otherwise: for anything but 0 PAM
 * goes on to the password. */

#include "passcode.h"

#include <pwd.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* The tests have a folder of their own; PAM gives no such variable. */
#define FOLDER_VARIABLE "MFRUITOS_PASSCODE_FOLDER"

int
main (int argc, char **argv)
{
  if (argc == 2 && g_str_equal (argv[1], "--version"))
    {
      g_print ("mfruitos-passcode %s\n", SYSTEM_VERSION);
      return 0;
    }
  const char *user = g_getenv ("PAM_USER");
  const char *folder = g_getenv (FOLDER_VARIABLE);
  if (folder == NULL || *folder == '\0')
    folder = SYSTEM_PASSCODE_FOLDER;
  if (argc != 2 || user == NULL)
    {
      g_printerr ("mfruitos-passcode: PAM runs it, with has, check or renew\n");
      return 2;
    }
  const struct passwd *person = getpwnam (user);
  if (person == NULL || person->pw_uid == 0)
    return 1;
  guint uid = person->pw_uid;

  if (g_str_equal (argv[1], "has"))
    return system_passcode_usable (folder, user, uid) ? 0 : 1;
  if (g_str_equal (argv[1], "renew"))
    return system_passcode_renew (folder, uid, NULL) ? 0 : 1;
  if (!g_str_equal (argv[1], "check"))
    return 2;

  /* It ends with a zero byte. One that is longer is no passcode. */
  char typed[64] = { 0 };
  gsize length = 0;
  gssize got;
  while (length < sizeof typed - 1 && (got = read (STDIN_FILENO, typed + length, sizeof typed - 1 - length)) > 0)
    length += (gsize) got;
  SystemPasscodeAnswer answer = SYSTEM_PASSCODE_WRONG;
  g_autoptr (GError) error = NULL;
  gboolean checked = system_passcode_valid (typed)
                     && system_passcode_check (folder, user, uid, typed, &answer, &error);
  explicit_bzero (typed, sizeof typed);
  if (error != NULL)
    g_printerr ("mfruitos-passcode: %s\n", error->message);
  return checked && answer == SYSTEM_PASSCODE_RIGHT ? 0 : 1;
}
