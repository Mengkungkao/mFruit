#include "passcode.h"

#include <crypt.h>
#include <errno.h>
#include <fcntl.h>
#include <shadow.h>
#include <string.h>
#include <sys/file.h>
#include <unistd.h>

#include <glib/gstdio.h>

/* yescrypt, one step above Debian's default for passwords: 32 MB, and about
 * a fifth of a second on a Raspberry Pi 4. */
#define HASH_PREFIX "$y$"
#define HASH_COST 6

static char *
file_of (const char *folder, guint uid, const char *ending)
{
  return g_strdup_printf ("%s/%u%s", folder, uid, ending);
}

static gboolean
failed (GError **error, const char *what, const char *path)
{
  int why = errno;
  g_set_error (error, G_IO_ERROR, g_io_error_from_errno (why), "cannot %s %s: %s", what, path, g_strerror (why));
  return FALSE;
}

/* One at a time, among all the programs that use the folder; closing the
 * file lets go. */
static int
lock_folder (const char *folder, GError **error)
{
  g_autofree char *path = g_build_filename (folder, "lock", NULL);
  int fd = open (path, O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
  if (fd < 0)
    {
      failed (error, "open", path);
      return -1;
    }
  int result;
  do
    result = flock (fd, LOCK_EX);
  while (result != 0 && errno == EINTR);
  if (result != 0)
    {
      failed (error, "lock", path);
      close (fd);
      return -1;
    }
  return fd;
}

static gboolean
write_file_safely (const char *path, const char *text, GError **error)
{
  return g_file_set_contents_full (path, text, -1, G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, 0600,
                                   error);
}

static gboolean
remove_file (const char *path, GError **error)
{
  return g_unlink (path) == 0 || errno == ENOENT || failed (error, "delete", path);
}

/* The hash; NULL when there is none for this name: a number may have been
 * somebody else's. */
static char *
read_hash (const char *folder, const char *user, guint uid)
{
  g_autofree char *path = file_of (folder, uid, "");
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
  g_autofree char *needed = file_of (folder, uid, ".password");
  return hash != NULL && !g_file_test (needed, G_FILE_TEST_EXISTS);
}

static guint
read_tries (const char *path)
{
  g_autofree char *text = NULL;
  guint64 tries;
  if (!g_file_get_contents (path, &text, NULL, NULL))
    return 0;
  /* One that cannot be read counts as the last. */
  return g_ascii_string_to_unsigned (g_strchomp (text), 10, 0, SYSTEM_PASSCODE_TRIES, &tries, NULL)
         ? (guint) tries : SYSTEM_PASSCODE_TRIES;
}

static gboolean
forget_tries (const char *folder, guint uid, GError **error)
{
  g_autofree char *tries = file_of (folder, uid, ".tries");
  g_autofree char *needed = file_of (folder, uid, ".password");
  return remove_file (tries, error) && remove_file (needed, error);
}

static gboolean
check_locked (const char *folder, const char *user, guint uid, const char *code, SystemPasscodeAnswer *answer,
              GError **error)
{
  *answer = SYSTEM_PASSCODE_NEEDS_PASSWORD;
  if (!system_passcode_usable (folder, user, uid))
    return TRUE;
  g_autofree char *hash = read_hash (folder, user, uid);
  g_autofree char *tries_file = file_of (folder, uid, ".tries");
  g_autofree char *needed = file_of (folder, uid, ".password");
  if (hash == NULL)
    return TRUE;

  /* Counted first. */
  guint tries = read_tries (tries_file) + 1;
  g_autofree char *count = g_strdup_printf ("%u\n", MIN (tries, SYSTEM_PASSCODE_TRIES));
  if (!write_file_safely (tries_file, count, error)
      || (tries >= SYSTEM_PASSCODE_TRIES && !write_file_safely (needed, "", error)))
    return FALSE;
  if (tries > SYSTEM_PASSCODE_TRIES)
    return TRUE;
  if (matches (code, hash))
    {
      *answer = SYSTEM_PASSCODE_RIGHT;
      return forget_tries (folder, uid, error);
    }
  if (tries < SYSTEM_PASSCODE_TRIES)
    *answer = SYSTEM_PASSCODE_WRONG;
  return TRUE;
}

gboolean
system_passcode_check (const char *folder, const char *user, guint uid, const char *code,
                       SystemPasscodeAnswer *answer, GError **error)
{
  *answer = SYSTEM_PASSCODE_NEEDS_PASSWORD;
  /* Nobody has one: there may be no folder. */
  if (!system_passcode_usable (folder, user, uid))
    return TRUE;
  /* What cannot be one is no try: a password, at the login screen. */
  if (!system_passcode_valid (code))
    {
      *answer = SYSTEM_PASSCODE_WRONG;
      return TRUE;
    }
  int lock = lock_folder (folder, error);
  if (lock < 0)
    return FALSE;
  gboolean done = check_locked (folder, user, uid, code, answer, error);
  close (lock);
  return done;
}

gboolean
system_passcode_set (const char *folder, const char *user, guint uid, const char *code, GError **error)
{
  if (g_mkdir_with_parents (folder, 0755) != 0)
    return failed (error, "make", folder);
  char salt[CRYPT_GENSALT_OUTPUT_SIZE];
  /* With no bytes given, it takes the kernel's random ones. */
  if (crypt_gensalt_rn (HASH_PREFIX, HASH_COST, NULL, 0, salt, sizeof salt) == NULL)
    return failed (error, "make a salt for", "the passcode");
  struct crypt_data *data = g_new0 (struct crypt_data, 1);
  const char *hash = crypt_r (code, salt, data);
  g_autofree char *text = hash != NULL && hash[0] == '$' ? g_strdup_printf ("%s:%s\n", user, hash) : NULL;
  explicit_bzero (data, sizeof *data);
  g_free (data);
  if (text == NULL)
    return failed (error, "hash", "the passcode");
  int lock = lock_folder (folder, error);
  if (lock < 0)
    return FALSE;
  g_autofree char *path = file_of (folder, uid, "");
  gboolean done = write_file_safely (path, text, error) && forget_tries (folder, uid, error);
  close (lock);
  return done;
}

gboolean
system_passcode_remove (const char *folder, guint uid, GError **error)
{
  if (!g_file_test (folder, G_FILE_TEST_IS_DIR))
    return TRUE;
  int lock = lock_folder (folder, error);
  if (lock < 0)
    return FALSE;
  g_autofree char *path = file_of (folder, uid, "");
  gboolean done = remove_file (path, error) && forget_tries (folder, uid, error);
  close (lock);
  return done;
}

gboolean
system_passcode_renew (const char *folder, guint uid, GError **error)
{
  if (!g_file_test (folder, G_FILE_TEST_IS_DIR))
    return TRUE;
  int lock = lock_folder (folder, error);
  if (lock < 0)
    return FALSE;
  gboolean done = forget_tries (folder, uid, error);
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
