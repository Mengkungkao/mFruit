/* A person's passcode: six digits that open the login screen and the lock
 * screen in place of their password, and nothing else.
 *
 * The folder (/var/lib/mfruitos-passcode) has for each person, by number:
 *
 *   1000           their name and the passcode's hash, for root only
 *   1000.tries     how many wrong ones there were in a row
 *   1000.password  there when there were too many: the password is needed
 *
 * That the files are there is for anyone to see: the login screen looks.
 * A try is counted before it is checked, and on the disk, so that pulling
 * the plug does not win one. Nothing here logs what was typed. */
#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

#define SYSTEM_PASSCODE_FOLDER "/var/lib/mfruitos-passcode"
#define SYSTEM_PASSCODE_DIGITS 6
#define SYSTEM_PASSCODE_TRIES 5

typedef enum {
  SYSTEM_PASSCODE_RIGHT,
  SYSTEM_PASSCODE_WRONG,
  /* There is none, or there were too many wrong ones. */
  SYSTEM_PASSCODE_NEEDS_PASSWORD,
} SystemPasscodeAnswer;

/* Six digits, and nothing else. */
gboolean system_passcode_valid (const char *code);
/* Whether this person has one that can be used now. */
gboolean system_passcode_usable (const char *folder, const char *user, guint uid);
/* FALSE when it could not be checked. The last wrong try says that the
 * password is needed. */
gboolean system_passcode_check (const char *folder, const char *user, guint uid, const char *code,
                                SystemPasscodeAnswer *answer, GError **error);
gboolean system_passcode_set (const char *folder, const char *user, guint uid, const char *code, GError **error);
gboolean system_passcode_remove (const char *folder, guint uid, GError **error);
/* The password was right: the tries start again. */
gboolean system_passcode_renew (const char *folder, guint uid, GError **error);

/* Whether it is this person's password, by the file shadow (/etc/shadow). */
gboolean system_password_right (const char *shadow, const char *user, const char *password);

G_END_DECLS
