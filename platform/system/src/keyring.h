/* gnome-keyring, which keeps the passwords that apps save: has it open them,
 * or encrypt them with another password from now on. It is asked at its
 * control socket, as its own PAM module does, by a process that runs as the
 * person: it answers nobody else. */
#pragma once

#include "keys.h"

G_BEGIN_DECLS

/* As gnome-keyring numbers them (daemon/control/gkd-control-codes.h). */
typedef enum {
  SYSTEM_KEYRING_DONE,
  /* It was the wrong one. */
  SYSTEM_KEYRING_DENIED,
  /* Nobody knows: no answer, or none that makes sense. */
  SYSTEM_KEYRING_FAILED,
  /* It does not run for them: nothing happened. */
  SYSTEM_KEYRING_NO_DAEMON,
} SystemKeyringAnswer;

typedef struct {
  guint uid;
  guint gid;
  char *socket; /* /run/user/1000/keyring/control */
  char *file;   /* ~/.local/share/keyrings/login.keyring */
  char *copy;   /* the same with .before-passcode at the end */
} SystemKeyring;

/* Of this person; NULL when there is no such. root is "" or, in the tests, a
 * folder in place of /. Without one only root asks anybody's. */
SystemKeyring *system_keyring_new (const char *user, const char *root);
void system_keyring_free (SystemKeyring *keyring);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (SystemKeyring, system_keyring_free)

/* Opens the saved passwords; where there are none yet, they get this key. */
SystemKeyringAnswer system_keyring_open (const SystemKeyring *keyring, const char *key);
/* From now on to opens them, in place of from. With copies, the file as it is
 * now is kept beside it until system_keyring_forget_copy. */
SystemKeyringAnswer system_keyring_change (const SystemKeyring *keyring, const char *from, const char *to,
                                           gboolean copies);
void system_keyring_forget_copy (const SystemKeyring *keyring);

/* For who sets a passcode, with their password: both open the saved passwords
 * from now on (keys.h). FALSE when only the password does. */
gboolean system_keyring_share (const SystemKeyring *keyring, const SystemTries *tries, const char *user,
                               const char *password, const char *passcode, GError **error);
/* And for who removes it: only the password, as before there was one. */
gboolean system_keyring_unshare (const SystemKeyring *keyring, const SystemTries *tries, const char *user,
                                 const char *password, GError **error);

G_END_DECLS
