#include "passcode.h"

#include <crypt.h>
#include <errno.h>
#include <shadow.h>
#include <string.h>
#include <unistd.h>

#include <glib/gstdio.h>

/* yescrypt, one step above Debian's default for passwords: 32 MB, and about
 * a fifth of a second on a Raspberry Pi 4. */
#define HASH_PREFIX "$y$"
#define HASH_COST 6

/* The hash; NULL when there is none for this name: a number may have been
 * somebody else's. */
static char *
read_hash (const char *folder, const char *user, guint uid)
{
  g_autofree char *path = system_tries_file (folder, uid, "");
  g_autofree char *text = NULL;
  if (!g_file_get_contents (path, &text, NULL, NULL))
    return NULL;
  g_strchomp (text);
  char *colon = strchr (text, ':');
  if (colon == NULL)
    return NULL;
  *colon = '\0';
  return g_str_equal (text, user) && colon[1] == '$' ? g_strdup (colon + 1) : NULL;
}

/* Compares in the same time wherever they differ. */
static gboolean
same (const char *a, const char *b)
{
  gsize length = strlen (a);
  if (length != strlen (b))
    return FALSE;
  unsigned char differs = 0;
  for (gsize i = 0; i < length; i++)
    differs |= (unsigned char) a[i] ^ (unsigned char) b[i];
  return differs == 0;
}

static gboolean
matches (const char *secret, const char *hash)
{
  struct crypt_data *data = g_new0 (struct crypt_data, 1);
  const char *result = crypt_r (secret, hash, data);
  gboolean right = result != NULL && result[0] != '*' && same (result, hash);
  explicit_bzero (data, sizeof *data);
  g_free (data);
  return right;
}

gboolean
system_passcode_valid (const char *code)
{
  return strlen (code) == SYSTEM_PASSCODE_DIGITS && strspn (code, "0123456789") == SYSTEM_PASSCODE_DIGITS;
}

gboolean
system_passcode_usable (const char *folder, const char *user, guint uid)
{
  g_autofree char *hash = read_hash (folder, user, uid);
  g_autofree char *needed = system_tries_file (folder, uid, ".password");
  return hash != NULL && !g_file_test (needed, G_FILE_TEST_EXISTS);
}

/* With the folder locked. */
static gboolean
forget (const SystemTries *tries, guint uid, GError **error)
{
  g_autofree char *needed = system_tries_file (tries->folder, uid, ".password");
  return system_tries_forget (tries, uid, error) && system_tries_delete (needed, error);
}

static gboolean
check_locked (const SystemTries *tries, const char *user, guint uid, const char *code, SystemPasscodeAnswer *answer,
              GError **error)
{
  *answer = SYSTEM_PASSCODE_NEEDS_PASSWORD;
  g_autofree char *hash = read_hash (tries->folder, user, uid);
  if (hash == NULL || !system_passcode_usable (tries->folder, user, uid))
    return TRUE;
  if (system_tries_left (tries, uid, SYSTEM_TRIES_PASSCODE) > 0)
    {
      *answer = SYSTEM_PASSCODE_WAITS;
      return TRUE;
    }
  if (system_tries_same (tries, uid, SYSTEM_TRIES_PASSCODE, code))
    {
      *answer = SYSTEM_PASSCODE_WRONG;
      return TRUE;
    }

  /* Counted first. A count that cannot be read is the last one. */
  guint count = system_tries_count (tries, uid, SYSTEM_TRIES_PASSCODE, SYSTEM_PASSCODE_TRIES) + 1;
  gboolean last = count >= SYSTEM_PASSCODE_TRIES;
  g_autofree char *needed = system_tries_file (tries->folder, uid, ".password");
  if (!system_tries_keep (tries, uid, SYSTEM_TRIES_PASSCODE, MIN (count, SYSTEM_PASSCODE_TRIES), !last, error)
      || (last && !system_tries_write (needed, "", 0600, error)))
    return FALSE;
  if (count > SYSTEM_PASSCODE_TRIES)
    return TRUE;
  if (matches (code, hash))
    {
      *answer = SYSTEM_PASSCODE_RIGHT;
      return forget (tries, uid, error);
    }
  system_tries_remember (tries, uid, SYSTEM_TRIES_PASSCODE, code);
  if (!last)
    *answer = SYSTEM_PASSCODE_WRONG;
  return TRUE;
}

gboolean
system_passcode_check (const SystemTries *tries, const char *user, guint uid, const char *code,
                       SystemPasscodeAnswer *answer, GError **error)
{
  *answer = SYSTEM_PASSCODE_NEEDS_PASSWORD;
  /* Nobody has one: there may be no folder. */
  if (!system_passcode_usable (tries->folder, user, uid))
    return TRUE;
  /* What cannot be one is no try: a password, at the login screen. */
  if (!system_passcode_valid (code))
    {
      *answer = SYSTEM_PASSCODE_WRONG;
      return TRUE;
    }
  int lock = system_tries_lock (tries->folder, error);
  if (lock < 0)
    return FALSE;
  gboolean done = check_locked (tries, user, uid, code, answer, error);
  close (lock);
  return done;
}

gboolean
system_passcode_set (const SystemTries *tries, const char *user, guint uid, const char *code, GError **error)
{
  if (g_mkdir_with_parents (tries->folder, 0755) != 0)
    return system_tries_failed (error, "make", tries->folder);
  char salt[CRYPT_GENSALT_OUTPUT_SIZE];
  /* With no bytes given, it takes the kernel's random ones. */
  if (crypt_gensalt_rn (HASH_PREFIX, HASH_COST, NULL, 0, salt, sizeof salt) == NULL)
    return system_tries_failed (error, "make a salt for", "the passcode");
  struct crypt_data *data = g_new0 (struct crypt_data, 1);
  const char *hash = crypt_r (code, salt, data);
  g_autofree char *text = hash != NULL && hash[0] == '$' ? g_strdup_printf ("%s:%s\n", user, hash) : NULL;
  explicit_bzero (data, sizeof *data);
  g_free (data);
  if (text == NULL)
    return system_tries_failed (error, "hash", "the passcode");
  int lock = system_tries_lock (tries->folder, error);
  if (lock < 0)
    return FALSE;
  g_autofree char *path = system_tries_file (tries->folder, uid, "");
  gboolean done = system_tries_write (path, text, 0600, error) && forget (tries, uid, error);
  close (lock);
  return done;
}

gboolean
system_passcode_remove (const SystemTries *tries, guint uid, GError **error)
{
  if (!g_file_test (tries->folder, G_FILE_TEST_IS_DIR))
    return TRUE;
  int lock = system_tries_lock (tries->folder, error);
  if (lock < 0)
    return FALSE;
  g_autofree char *path = system_tries_file (tries->folder, uid, "");
  gboolean done = system_tries_delete (path, error) && forget (tries, uid, error);
  close (lock);
  return done;
}

gboolean
system_password_try (const SystemTries *tries, guint uid, const char *password, gboolean *may, GError **error)
{
  *may = TRUE;
  /* Nothing typed is no try. */
  if (*password == '\0')
    return TRUE;
  if (g_mkdir_with_parents (tries->folder, 0755) != 0)
    return system_tries_failed (error, "make", tries->folder);
  int lock = system_tries_lock (tries->folder, error);
  if (lock < 0)
    return FALSE;
  gboolean done = TRUE;
  if (system_tries_left (tries, uid, SYSTEM_TRIES_PASSWORD) > 0)
    *may = FALSE;
  /* At the login screen a wrong passcode goes on to be checked as the
   * password. */
  else if (!system_tries_same (tries, uid, SYSTEM_TRIES_PASSWORD, password)
           && !system_tries_same (tries, uid, SYSTEM_TRIES_PASSCODE, password))
    {
      /* One that cannot be read starts again: nobody is shut out for it. */
      guint count = system_tries_count (tries, uid, SYSTEM_TRIES_PASSWORD, 0) + 1;
      done = system_tries_keep (tries, uid, SYSTEM_TRIES_PASSWORD, count, TRUE, error);
      system_tries_remember (tries, uid, SYSTEM_TRIES_PASSWORD, password);
    }
  close (lock);
  return done;
}

gboolean
system_password_was_right (const SystemTries *tries, guint uid, GError **error)
{
  if (!g_file_test (tries->folder, G_FILE_TEST_IS_DIR))
    return TRUE;
  int lock = system_tries_lock (tries->folder, error);
  if (lock < 0)
    return FALSE;
  gboolean done = forget (tries, uid, error);
  close (lock);
  return done;
}

gboolean
system_password_right (const char *shadow, const char *user, const char *password)
{
  FILE *file = fopen (shadow, "re");
  if (file == NULL)
    return FALSE;
  gboolean right = FALSE;
  struct spwd entry, *found = NULL;
  char buffer[2048];
  while (fgetspent_r (file, &entry, buffer, sizeof buffer, &found) == 0 && found != NULL)
    if (g_strcmp0 (found->sp_namp, user) == 0)
      {
        /* An empty one, or a locked one, is never right. */
        right = found->sp_pwdp != NULL && found->sp_pwdp[0] == '$' && matches (password, found->sp_pwdp);
        break;
      }
  explicit_bzero (buffer, sizeof buffer);
  fclose (file);
  return right;
}
