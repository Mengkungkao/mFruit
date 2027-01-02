/* A person's passcode: six digits that open the login screen and the lock
 * screen in place of their password, and their saved passwords (keys.h).
 *
 * The folder (/var/lib/mfruitos-passcode) has for each person, by number:
 *
 *   1000           their name and the passcode's hash, for root only
 *   1000.password  there when there were too many wrong ones: the password is
 *                  needed
 *
 * with what tries.h keeps (how many wrong ones there were, and how long the
 * next one waits) and the key of their saved passwords (keys.h). That the files are there is for anyone to see: the login
 * screen looks. Nothing here logs what was typed. */
#pragma once

#include "tries.h"

G_BEGIN_DECLS

#define SYSTEM_PASSCODE_DIGITS 6
#define SYSTEM_PASSCODE_TRIES 10

typedef enum {
  SYSTEM_PASSCODE_RIGHT,
  SYSTEM_PASSCODE_WRONG,
  /* Not checked: it has to wait after the wrong ones before it. */
  SYSTEM_PASSCODE_WAITS,
  /* There is none, or there were too many wrong ones. */
  SYSTEM_PASSCODE_NEEDS_PASSWORD,
} SystemPasscodeAnswer;

/* Six digits, and nothing else. */
gboolean system_passcode_valid (const char *code);
/* Whether this person has one that can be used now. */
gboolean system_passcode_usable (const char *folder, const char *user, guint uid);
/* FALSE when it could not be checked. The last wrong try says that the
 * password is needed. */
gboolean system_passcode_check (const SystemTries *tries, const char *user, guint uid, const char *code,
                                SystemPasscodeAnswer *answer, GError **error);
gboolean system_passcode_set (const SystemTries *tries, const char *user, guint uid, const char *code, GError **error);
gboolean system_passcode_remove (const SystemTries *tries, guint uid, GError **error);

/* Before a password is checked: whether it may be now. It is counted as a
 * wrong one until system_password_was_right, unless it is the last one again,
 * or what was just counted as a passcode. FALSE when it could not be counted;
 * may is TRUE then: a full card does not shut anyone out. */
gboolean system_password_try (const SystemTries *tries, guint uid, const char *password, gboolean *may,
                              GError **error);
/* The password, or the passcode, was right: all wrong tries are forgotten,
 * and the passcode works again. */
gboolean system_password_was_right (const SystemTries *tries, guint uid, GError **error);
/* Whether it is this person's password, by the file shadow (/etc/shadow). */
gboolean system_password_right (const char *shadow, const char *user, const char *password);

G_END_DECLS
