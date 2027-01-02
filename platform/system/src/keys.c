#include "keys.h"

#include <crypt.h>
#include <errno.h>
#include <gcrypt.h>
#include <string.h>
#include <unistd.h>

#include <glib/gstdio.h>

/* As for the passcode's hash (passcode.c). Each has a salt of its own: with
 * the hash's the hash would be the key. */
#define STRETCH_PREFIX "$y$"
#define STRETCH_COST 6

#define KEY_BYTES 32
#define NONCE_BYTES 12
#define TAG_BYTES 16
/* The key is kept as the letters it is used as. */
#define KEY_LETTERS (2 * KEY_BYTES)
#define SEALED_BYTES (KEY_LETTERS + TAG_BYTES)

#define ENDING ".keyring"
#define IN_MEMORY ".key"

/* By SystemTriesKind: how its line starts. */
static const char * const NAMES[] = { "passcode", "password" };

static void
start_gcrypt (void)
{
  static gsize started = 0;
  if (g_once_init_enter (&started))
    {
      gcry_check_version (NULL);
      /* No memory that is locked: root's pages are as safe as the key in
       * gnome-keyring's. */
      gcry_control (GCRYCTL_DISABLE_SECMEM, 0);
      gcry_control (GCRYCTL_INITIALIZATION_FINISHED, 0);
      g_once_init_leave (&started, 1);
    }
}

void
system_keys_free (char *key)
{
  if (key != NULL)
    explicit_bzero (key, strlen (key));
  g_free (key);
}

/* Bytes as letters, and back. */
static char *
to_letters (const unsigned char *bytes, gsize length)
{
  GString *text = g_string_sized_new (2 * length);
  for (gsize i = 0; i < length; i++)
    g_string_append_printf (text, "%02x", bytes[i]);
  return g_string_free_and_steal (text);
}

static gboolean
from_letters (const char *text, unsigned char *bytes, gsize length)
{
  if (strlen (text) != 2 * length)
    return FALSE;
  for (gsize i = 0; i < length; i++)
    {
      int high = g_ascii_xdigit_value (text[2 * i]), low = g_ascii_xdigit_value (text[2 * i + 1]);
      if (high < 0 || low < 0)
        return FALSE;
      bytes[i] = (unsigned char) (high << 4 | low);
    }
  return TRUE;
}

/* What the secret encrypts with. It takes a fifth of a second on a Raspberry
 * Pi 4, on purpose. */
static gboolean
stretch (const char *secret, const char *salt, unsigned char with[32])
{
  struct crypt_data *data = g_new0 (struct crypt_data, 1);
  const char *result = crypt_r (secret, salt, data);
  gboolean done = result != NULL && g_str_has_prefix (result, STRETCH_PREFIX);
  if (done)
    gcry_md_hash_buffer (GCRY_MD_SHA256, with, result, strlen (result));
  explicit_bzero (data, sizeof *data);
  g_free (data);
  return done;
}

/* AES-256-GCM, for this person and this kind of secret only. */
static gcry_cipher_hd_t
cipher_for (const char *user, SystemTriesKind kind, const unsigned char with[32], const unsigned char *nonce)
{
  gcry_cipher_hd_t cipher;
  if (gcry_cipher_open (&cipher, GCRY_CIPHER_AES256, GCRY_CIPHER_MODE_GCM, 0) != 0)
    return NULL;
  g_autofree char *about = g_strdup_printf ("mfruitos-keyring 1 %s %s", NAMES[kind], user);
  if (gcry_cipher_setkey (cipher, with, 32) == 0 && gcry_cipher_setiv (cipher, nonce, NONCE_BYTES) == 0
      && gcry_cipher_authenticate (cipher, about, strlen (about)) == 0)
    return cipher;
  gcry_cipher_close (cipher);
  return NULL;
}

/* "salt:nonce:sealed", or NULL. */
static char *
seal (const char *user, SystemTriesKind kind, const char *secret, const char *key)
{
  start_gcrypt ();
  char salt[CRYPT_GENSALT_OUTPUT_SIZE];
  if (strlen (key) != KEY_LETTERS
      || crypt_gensalt_rn (STRETCH_PREFIX, STRETCH_COST, NULL, 0, salt, sizeof salt) == NULL)
    return NULL;
  unsigned char with[32], nonce[NONCE_BYTES], sealed[SEALED_BYTES];
  if (!stretch (secret, salt, with))
    return NULL;
  gcry_randomize (nonce, sizeof nonce, GCRY_STRONG_RANDOM);
  gcry_cipher_hd_t cipher = cipher_for (user, kind, with, nonce);
  explicit_bzero (with, sizeof with);
  if (cipher == NULL)
    return NULL;
  gcry_cipher_final (cipher);
  gboolean done = gcry_cipher_encrypt (cipher, sealed, KEY_LETTERS, key, KEY_LETTERS) == 0
                  && gcry_cipher_gettag (cipher, sealed + KEY_LETTERS, TAG_BYTES) == 0;
  gcry_cipher_close (cipher);
  if (!done)
    return NULL;
  g_autofree char *first = to_letters (nonce, sizeof nonce);
  g_autofree char *second = to_letters (sealed, sizeof sealed);
  return g_strdup_printf ("%s:%s:%s", salt, first, second);
}

static char *
unseal (const char *user, SystemTriesKind kind, const char *secret, const char *line)
{
  start_gcrypt ();
  g_auto (GStrv) parts = g_strsplit (line, ":", -1);
  unsigned char with[32], nonce[NONCE_BYTES], sealed[SEALED_BYTES];
  if (g_strv_length (parts) != 3 || !g_str_has_prefix (parts[0], STRETCH_PREFIX)
      || !from_letters (parts[1], nonce, sizeof nonce) || !from_letters (parts[2], sealed, sizeof sealed)
      || !stretch (secret, parts[0], with))
    return NULL;
  gcry_cipher_hd_t cipher = cipher_for (user, kind, with, nonce);
  explicit_bzero (with, sizeof with);
  if (cipher == NULL)
    return NULL;
  char *key = g_malloc0 (KEY_LETTERS + 1);
  gcry_cipher_final (cipher);
  gboolean right = gcry_cipher_decrypt (cipher, key, KEY_LETTERS, sealed, KEY_LETTERS) == 0
                   && gcry_cipher_checktag (cipher, sealed + KEY_LETTERS, TAG_BYTES) == 0;
  gcry_cipher_close (cipher);
  if (right)
    return key;
  explicit_bzero (key, KEY_LETTERS);
  g_free (key);
  return NULL;
}

/* The file --------------------------------------------------------------------------------- */

/* Its lines by kind, each without its name; NULL for what is not there. FALSE
 * when there is none for this name: a number may have been somebody else's. */
static gboolean
read_lines (const SystemTries *tries, const char *user, guint uid, char *lines[2])
{
  lines[SYSTEM_TRIES_PASSCODE] = lines[SYSTEM_TRIES_PASSWORD] = NULL;
  g_autofree char *path = system_tries_file (tries->folder, uid, ENDING);
  g_autofree char *text = NULL;
  if (!g_file_get_contents (path, &text, NULL, NULL))
    return FALSE;
  g_auto (GStrv) all = g_strsplit (text, "\n", -1);
  g_autofree char *name = g_strdup_printf ("name:%s", user);
  if (all[0] == NULL || !g_str_equal (all[0], name))
    return FALSE;
  for (guint i = 1; all[i] != NULL; i++)
    for (guint kind = 0; kind < G_N_ELEMENTS (NAMES); kind++)
      {
        gsize length = strlen (NAMES[kind]);
        if (strncmp (all[i], NAMES[kind], length) == 0 && all[i][length] == ':' && lines[kind] == NULL)
          lines[kind] = g_strdup (all[i] + length + 1);
      }
  return TRUE;
}

/* Puts line in the place of this kind's, or takes that away. */
static gboolean
write_line (const SystemTries *tries, const char *user, guint uid, SystemTriesKind kind, const char *line,
            GError **error)
{
  if (g_mkdir_with_parents (tries->folder, 0755) != 0)
    return system_tries_failed (error, "make", tries->folder);
  int lock = system_tries_lock (tries->folder, error);
  if (lock < 0)
    return FALSE;
  char *lines[2];
  gboolean done = TRUE;
  if (read_lines (tries, user, uid, lines) || line != NULL)
    {
      g_free (lines[kind]);
      lines[kind] = g_strdup (line);
      g_autoptr (GString) text = g_string_new (NULL);
      g_string_printf (text, "name:%s\n", user);
      for (guint i = 0; i < G_N_ELEMENTS (NAMES); i++)
        if (lines[i] != NULL)
          g_string_append_printf (text, "%s:%s\n", NAMES[i], lines[i]);
      g_autofree char *path = system_tries_file (tries->folder, uid, ENDING);
      done = system_tries_write (path, text->str, 0600, error);
    }
  g_free (lines[0]);
  g_free (lines[1]);
  close (lock);
  return done;
}

gboolean
system_keys_kept (const SystemTries *tries, const char *user, guint uid)
{
  char *lines[2];
  gboolean kept = read_lines (tries, user, uid, lines);
  g_free (lines[0]);
  g_free (lines[1]);
  return kept;
}

char *
system_keys_new (void)
{
  start_gcrypt ();
  unsigned char bytes[KEY_BYTES];
  gcry_randomize (bytes, sizeof bytes, GCRY_STRONG_RANDOM);
  char *key = to_letters (bytes, sizeof bytes);
  explicit_bzero (bytes, sizeof bytes);
  return key;
}

char *
system_keys_open (const SystemTries *tries, const char *user, guint uid, SystemTriesKind kind, const char *secret)
{
  char *lines[2];
  read_lines (tries, user, uid, lines);
  char *key = lines[kind] != NULL ? unseal (user, kind, secret, lines[kind]) : NULL;
  g_free (lines[0]);
  g_free (lines[1]);
  return key;
}

gboolean
system_keys_seal (const SystemTries *tries, const char *user, guint uid, SystemTriesKind kind, const char *secret,
                  const char *key, GError **error)
{
  g_autofree char *line = seal (user, kind, secret, key);
  if (line == NULL)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_FAILED, "cannot encrypt the key of the saved passwords");
      return FALSE;
    }
  return write_line (tries, user, uid, kind, line, error);
}

gboolean
system_keys_unseal (const SystemTries *tries, const char *user, guint uid, SystemTriesKind kind, GError **error)
{
  return !system_keys_kept (tries, user, uid) || write_line (tries, user, uid, kind, NULL, error);
}

gboolean
system_keys_delete (const SystemTries *tries, guint uid, GError **error)
{
  system_keys_forget (tries, uid);
  g_autofree char *path = system_tries_file (tries->folder, uid, ENDING);
  return system_tries_delete (path, error);
}

/* In memory -------------------------------------------------------------------------------- */

void
system_keys_remember (const SystemTries *tries, guint uid, const char *key)
{
  g_autofree char *path = system_tries_file (tries->memory, uid, IN_MEMORY);
  /* Without it, a new password or passcode does not get the key by itself. */
  if (g_mkdir_with_parents (tries->memory, 0700) != 0
      || !g_file_set_contents_full (path, key, -1, G_FILE_SET_CONTENTS_CONSISTENT, 0600, NULL))
    g_unlink (path);
}

char *
system_keys_known (const SystemTries *tries, guint uid)
{
  g_autofree char *path = system_tries_file (tries->memory, uid, IN_MEMORY);
  char *key = NULL;
  gsize length;
  if (!g_file_get_contents (path, &key, &length, NULL))
    return NULL;
  if (length == KEY_LETTERS)
    return key;
  system_keys_free (key);
  return NULL;
}

void
system_keys_forget (const SystemTries *tries, guint uid)
{
  g_autofree char *path = system_tries_file (tries->memory, uid, IN_MEMORY);
  g_unlink (path);
}

void
system_keys_seen (const SystemTries *tries, const char *user, guint uid, SystemTriesKind kind, const char *secret)
{
  if (!system_keys_kept (tries, user, uid))
    return;
  system_autokey char *key = system_keys_open (tries, user, uid, kind, secret);
  if (key != NULL)
    {
      system_keys_remember (tries, uid, key);
      return;
    }
  key = system_keys_known (tries, uid);
  g_autoptr (GError) error = NULL;
  if (key != NULL && !system_keys_seal (tries, user, uid, kind, secret, key, &error))
    g_warning ("the key of %s's saved passwords: %s", user, error->message);
}
