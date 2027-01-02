/* The key of a person's saved passwords, for who has a passcode.
 *
 * gnome-keyring encrypts the passwords that apps save with one password. That
 * is the login password, as a rule, and then a passcode cannot open them. So
 * they get a long random key, and that is kept twice: once encrypted with the
 * password, and once with the passcode. Either opens it.
 *
 * The folder of passcode.h has for each person, by number:
 *
 *   1000.keyring   their name, and the key as the password and the passcode
 *                  open it, for root only. That it is there is for anyone to
 *                  see: then the passcode opens the saved passwords.
 *
 * Losing that file is losing the saved passwords. While the person is logged
 * in the key is in memory too (/run/mfruitos-passcode), for root only, so that
 * a new password or passcode gets it.
 *
 * Neither the password nor the passcode is kept. Who has the SD card can try
 * all passcodes against it, as against the passcode's hash. */
#pragma once

#include "tries.h"

G_BEGIN_DECLS

/* Whether this person has a key. */
gboolean system_keys_kept (const SystemTries *tries, const char *user, guint uid);
/* A new one, in letters that gnome-keyring takes as a password. */
char *system_keys_new (void);
/* With what kind of secret is it opened; NULL when that is wrong, or there is
 * none. */
char *system_keys_open (const SystemTries *tries, const char *user, guint uid, SystemTriesKind kind,
                        const char *secret);
/* From now on secret opens it, in place of an earlier one of its kind. */
gboolean system_keys_seal (const SystemTries *tries, const char *user, guint uid, SystemTriesKind kind,
                           const char *secret, const char *key, GError **error);
/* No passcode opens it any more, or no password. */
gboolean system_keys_unseal (const SystemTries *tries, const char *user, guint uid, SystemTriesKind kind,
                             GError **error);
/* All of it goes, from memory too. */
gboolean system_keys_delete (const SystemTries *tries, guint uid, GError **error);

/* The key in memory. */
void system_keys_remember (const SystemTries *tries, guint uid, const char *key);
char *system_keys_known (const SystemTries *tries, guint uid);
void system_keys_forget (const SystemTries *tries, guint uid);

/* This secret of theirs is right: it opens the key, which is then known, or
 * it is a new one and gets the key that is known. */
void system_keys_seen (const SystemTries *tries, const char *user, guint uid, SystemTriesKind kind, const char *secret);

/* Overwrites it first. */
void system_keys_free (char *key);
static inline void
system_keys_clear (char **key)
{
  system_keys_free (*key);
}
#define system_autokey __attribute__ ((cleanup (system_keys_clear)))

G_END_DECLS
