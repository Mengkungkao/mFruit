/* struct ucred */
#define _GNU_SOURCE

#include "keyring.h"

#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <pwd.h>
#include <signal.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

/* gkd-control-codes.h */
#define OPERATION_UNLOCK 1
#define OPERATION_CHANGE 2
/* systemd starts it when it is asked, which may take a moment on a slow card. */
#define PATIENCE 20

SystemKeyring *
system_keyring_new (const char *user, const char *root)
{
  struct passwd entry, *found = NULL;
  char buffer[4096];
  if (getpwnam_r (user, &entry, buffer, sizeof buffer, &found) != 0 || found == NULL || found->pw_uid == 0
      || (*root == '\0' && geteuid () != 0))
    return NULL;
  SystemKeyring *keyring = g_new0 (SystemKeyring, 1);
  keyring->uid = found->pw_uid;
  keyring->gid = found->pw_gid;
  keyring->socket = g_strdup_printf ("%s/run/user/%u/keyring/control", root, found->pw_uid);
  keyring->file = g_strdup_printf ("%s%s/.local/share/keyrings/login.keyring", root, found->pw_dir);
  /* gnome-keyring takes every file whose name ends with .keyring for one. */
  keyring->copy = g_strconcat (keyring->file, ".before-passcode", NULL);
  return keyring;
}

void
system_keyring_free (SystemKeyring *keyring)
{
  g_free (keyring->socket);
  g_free (keyring->file);
  g_free (keyring->copy);
  g_free (keyring);
}

/* As the person --------------------------------------------------------------------------------
 *
 * What follows runs in a process of its own, made by fork() where there may be
 * other threads: it may only call what a signal handler may. */

typedef struct {
  const SystemKeyring *keyring;
  const struct sockaddr_un *address;
  const unsigned char *packet;
  gsize length;
  gboolean copies;
  gboolean forgets;
} Errand;

static gboolean
put (int fd, const unsigned char *bytes, gsize length)
{
  while (length > 0)
    {
      gssize sent = write (fd, bytes, length);
      if (sent < 0 && errno == EINTR)
        continue;
      if (sent <= 0)
        return FALSE;
      bytes += sent;
      length -= (gsize) sent;
    }
  return TRUE;
}

static gboolean
get (int fd, unsigned char *bytes, gsize length)
{
  while (length > 0)
    {
      gssize got = read (fd, bytes, length);
      if (got < 0 && errno == EINTR)
        continue;
      if (got <= 0)
        return FALSE;
      bytes += got;
      length -= (gsize) got;
    }
  return TRUE;
}

static void
copy_file (const SystemKeyring *keyring)
{
  int from = open (keyring->file, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
  if (from < 0)
    return;
  unlink (keyring->copy);
  int to = open (keyring->copy, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
  unsigned char block[4096];
  gssize got = -1;
  while (to >= 0 && (got = read (from, block, sizeof block)) > 0)
    if (!put (to, block, (gsize) got))
      {
        got = -1;
        break;
      }
  if (to >= 0 && (got != 0 || fsync (to) != 0))
    unlink (keyring->copy);
  if (to >= 0)
    close (to);
  close (from);
}

static SystemKeyringAnswer
run_errand (const Errand *errand)
{
  const SystemKeyring *keyring = errand->keyring;
  if (getuid () != keyring->uid
      && (setgroups (0, NULL) != 0 || setgid (keyring->gid) != 0 || setuid (keyring->uid) != 0))
    return SYSTEM_KEYRING_NO_DAEMON;
  signal (SIGPIPE, SIG_IGN);
  signal (SIGALRM, SIG_DFL);
  alarm (PATIENCE);
  if (errand->forgets)
    return unlink (keyring->copy) == 0 ? SYSTEM_KEYRING_DONE : SYSTEM_KEYRING_FAILED;

  int fd = socket (AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
  struct ucred peer;
  socklen_t size = sizeof peer;
  if (fd < 0 || connect (fd, (const struct sockaddr *) errand->address, sizeof *errand->address) != 0
      /* The password goes to nobody else. */
      || getsockopt (fd, SOL_SOCKET, SO_PEERCRED, &peer, &size) != 0 || peer.uid != keyring->uid)
    return SYSTEM_KEYRING_NO_DAEMON;
  if (errand->copies)
    copy_file (keyring);
  unsigned char answer[8];
  /* One byte by which it looks who asks; then the request, all at once. */
  if (!put (fd, (const unsigned char *) "", 1) || !put (fd, errand->packet, errand->length)
      || !get (fd, answer, sizeof answer))
    return SYSTEM_KEYRING_FAILED;
  /* Its length, 8, and what came of it. */
  static const unsigned char start[7] = { 0, 0, 0, 8, 0, 0, 0 };
  if (memcmp (answer, start, sizeof start) != 0 || answer[7] > SYSTEM_KEYRING_NO_DAEMON)
    return SYSTEM_KEYRING_FAILED;
  return (SystemKeyringAnswer) answer[7];
}

/* --------------------------------------------------------------------------------------------- */

static SystemKeyringAnswer
send_someone (const Errand *errand)
{
  pid_t child = fork ();
  if (child < 0)
    return SYSTEM_KEYRING_NO_DAEMON;
  if (child == 0)
    _exit (run_errand (errand));
  int status;
  pid_t ended;
  do
    ended = waitpid (child, &status, 0);
  while (ended < 0 && errno == EINTR);
  return ended == child && WIFEXITED (status) && WEXITSTATUS (status) <= SYSTEM_KEYRING_NO_DAEMON
         ? (SystemKeyringAnswer) WEXITSTATUS (status) : SYSTEM_KEYRING_FAILED;
}

static void
add_number (GByteArray *packet, gsize number)
{
  guint32 big = GUINT32_TO_BE ((guint32) number);
  g_byte_array_append (packet, (const guint8 *) &big, sizeof big);
}

static SystemKeyringAnswer
request (const SystemKeyring *keyring, guint operation, const char *first, const char *second, gboolean copies)
{
  struct sockaddr_un address = { .sun_family = AF_UNIX };
  if (g_strlcpy (address.sun_path, keyring->socket, sizeof address.sun_path) >= sizeof address.sun_path)
    return SYSTEM_KEYRING_NO_DAEMON;
  const char *words[] = { first, second };
  gsize length = 8;
  for (guint i = 0; i < G_N_ELEMENTS (words); i++)
    length += words[i] != NULL ? 4 + strlen (words[i]) : 0;
  /* All of it at once, so that no copy of a password is left behind. */
  GByteArray *packet = g_byte_array_sized_new ((guint) length);
  add_number (packet, length);
  add_number (packet, operation);
  for (guint i = 0; i < G_N_ELEMENTS (words); i++)
    if (words[i] != NULL)
      {
        add_number (packet, strlen (words[i]));
        g_byte_array_append (packet, (const guint8 *) words[i], (guint) strlen (words[i]));
      }
  const Errand errand = { keyring, &address, packet->data, packet->len, copies, FALSE };
  SystemKeyringAnswer answer = send_someone (&errand);
  explicit_bzero (packet->data, packet->len);
  g_byte_array_unref (packet);
  return answer;
}

SystemKeyringAnswer
system_keyring_open (const SystemKeyring *keyring, const char *key)
{
  return request (keyring, OPERATION_UNLOCK, key, NULL, FALSE);
}

SystemKeyringAnswer
system_keyring_change (const SystemKeyring *keyring, const char *from, const char *to, gboolean copies)
{
  return request (keyring, OPERATION_CHANGE, from, to, copies);
}

void
system_keyring_forget_copy (const SystemKeyring *keyring)
{
  const Errand errand = { keyring, NULL, NULL, 0, FALSE, TRUE };
  send_someone (&errand);
}

/* Passcodes --------------------------------------------------------------------------------- */

/* The key, by this password or from memory; NULL when neither has it. */
static char *
find_key (const SystemTries *tries, const char *user, guint uid, const char *password)
{
  char *key = system_keys_open (tries, user, uid, SYSTEM_TRIES_PASSWORD, password);
  return key != NULL ? key : system_keys_known (tries, uid);
}

gboolean
system_keyring_share (const SystemKeyring *keyring, const SystemTries *tries, const char *user, const char *password,
                      const char *passcode, GError **error)
{
  guint uid = keyring->uid;
  system_autokey char *key = find_key (tries, user, uid, password);
  gboolean fresh = key == NULL;
  if (fresh && system_keys_kept (tries, user, uid))
    {
      /* The password was changed without this, and nobody used the passcode
       * since the login. The old password still opens them. */
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED,
                           "the password does not open the key they have");
      system_keys_unseal (tries, user, uid, SYSTEM_TRIES_PASSCODE, NULL);
      return FALSE;
    }
  if (fresh)
    key = system_keys_new ();
  /* On the card first: once gnome-keyring has the key, nothing else opens
   * them. */
  if (!system_keys_seal (tries, user, uid, SYSTEM_TRIES_PASSWORD, password, key, error)
      || !system_keys_seal (tries, user, uid, SYSTEM_TRIES_PASSCODE, passcode, key, error))
    {
      if (fresh)
        system_keys_delete (tries, uid, NULL);
      return FALSE;
    }
  /* With a key from before it is denied, as a rule: gnome-keyring has it. */
  SystemKeyringAnswer answer = system_keyring_change (keyring, password, key, fresh);
  if (answer == SYSTEM_KEYRING_FAILED)
    answer = system_keyring_open (keyring, key);
  if (fresh && (answer == SYSTEM_KEYRING_DENIED || answer == SYSTEM_KEYRING_NO_DAEMON))
    {
      system_keys_delete (tries, uid, NULL);
      system_keyring_forget_copy (keyring);
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED,
                           answer == SYSTEM_KEYRING_DENIED ? "the password does not open them"
                                                           : "gnome-keyring does not run");
      return FALSE;
    }
  system_keys_remember (tries, uid, key);
  return TRUE;
}

gboolean
system_keyring_unshare (const SystemKeyring *keyring, const SystemTries *tries, const char *user, const char *password,
                        GError **error)
{
  guint uid = keyring->uid;
  if (!system_keys_kept (tries, user, uid))
    return TRUE;
  system_autokey char *key = find_key (tries, user, uid, password);
  if (key != NULL && system_keyring_change (keyring, key, password, FALSE) == SYSTEM_KEYRING_DONE)
    {
      system_keyring_forget_copy (keyring);
      return system_keys_delete (tries, uid, error);
    }
  /* They keep the key, which then the password alone opens. */
  return (key == NULL || system_keys_seal (tries, user, uid, SYSTEM_TRIES_PASSWORD, password, key, error))
         && system_keys_unseal (tries, user, uid, SYSTEM_TRIES_PASSCODE, error);
}
