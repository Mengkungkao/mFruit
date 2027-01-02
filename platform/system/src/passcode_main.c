/* mfruitos-passcode: what PAM runs at the login screen, as root, for the
 * person in $PAM_USER (pam_exec, in /etc/pam.d/mfruitos-login):
 *
 *   has     whether they have a passcode that can be used now
 *   check   whether what PAM hands over on the standard input is it
 *   refuse  whether that may not be checked as their password now, because it
 *           was wrong too often; if it may, it is counted
 *   renew   what PAM hands over was right as their password: the wrong tries
 *           are forgotten
 *   keyring at the start of the session: opens their saved passwords, with the
 *           key that check or renew found (keys.h); at its end: forgets the key
 *
 * It ends with 0 for yes, and says nothing otherwise. Without it, or when it
 * fails, nobody is refused: PAM goes on to the password.
 *
 * mfruitos-waits.service runs it too:
 *
 *   waits   takes the waits away that are over, and ends after the last one */

#include "keyring.h"
#include "passcode.h"

#include <pwd.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* The tests have folders of their own; PAM gives no such variables. */
#define FOLDER_VARIABLE "MFRUITOS_PASSCODE_FOLDER"
#define MEMORY_VARIABLE "MFRUITOS_PASSCODE_MEMORY"
/* In the place of /, for what belongs to gnome-keyring. */
#define ROOT_VARIABLE "MFRUITOS_PASSCODE_ROOT"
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

/* Their key is known only when they have one and typed what opens it. */
static int
serve_keyring (const SystemTries *tries, const char *user, guint uid)
{
  if (g_strcmp0 (g_getenv ("PAM_TYPE"), "close_session") == 0)
    {
      system_keys_forget (tries, uid);
      return 0;
    }
  system_autokey char *key = system_keys_known (tries, uid);
  g_autoptr (SystemKeyring) keyring = system_keyring_new (user, variable_or (ROOT_VARIABLE, ""));
  if (key == NULL || keyring == NULL)
    return 1;
  SystemKeyringAnswer answer;
  /* The person's systemd has just started, and its socket may not be there. */
  for (int tries_left = 20;
       (answer = system_keyring_open (keyring, key)) == SYSTEM_KEYRING_NO_DAEMON && tries_left > 0; tries_left--)
    g_usleep (G_USEC_PER_SEC / 10);
  if (answer == SYSTEM_KEYRING_DONE)
    system_keyring_forget_copy (keyring);
  return answer == SYSTEM_KEYRING_DONE ? 0 : 1;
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
      g_printerr ("mfruitos-passcode: PAM runs it, with has, check, refuse, renew or keyring\n");
      return 2;
    }
  const struct passwd *person = getpwnam (user);
  if (person == NULL || person->pw_uid == 0)
    return 1;
  guint uid = person->pw_uid;

  if (g_str_equal (argv[1], "has"))
    return system_passcode_usable (tries.folder, user, uid)
           && system_tries_left (&tries, uid, SYSTEM_TRIES_PASSCODE) == 0 ? 0 : 1;
  if (g_str_equal (argv[1], "keyring"))
    return serve_keyring (&tries, user, uid);
  gboolean refuse = g_str_equal (argv[1], "refuse");
  gboolean renew = g_str_equal (argv[1], "renew");
  if (!refuse && !renew && !g_str_equal (argv[1], "check"))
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
  else if (renew)
    {
      yes = system_password_was_right (&tries, uid, &error);
      if (*typed != '\0')
        system_keys_seen (&tries, user, uid, SYSTEM_TRIES_PASSWORD, typed);
    }
  else
    {
      SystemPasscodeAnswer answer = SYSTEM_PASSCODE_WRONG;
      yes = system_passcode_valid (typed) && system_passcode_check (&tries, user, uid, typed, &answer, &error)
            && answer == SYSTEM_PASSCODE_RIGHT;
      if (yes)
        system_keys_seen (&tries, user, uid, SYSTEM_TRIES_PASSCODE, typed);
    }
  explicit_bzero (typed, sizeof typed);
  if (error != NULL)
    g_printerr ("mfruitos-passcode: %s\n", error->message);
  return yes ? 0 : 1;
}
