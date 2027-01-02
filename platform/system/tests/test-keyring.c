/* gnome-keyring, asked at its control socket: a stand-in that keeps what it is
 * sent, and the real one, in a home and on a bus of the test's own. */

#include "keyring.h"
#include "helpers.h"

#include <errno.h>
#include <pwd.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>

typedef struct {
  char *dir;
  char *user;
  guint uid;
  SystemTries tries;
  char *folder;
  char *memory;
  SystemKeyring *keyring;
  GTestDBus *bus;
  GPid daemon;
} Place;

static void
set_up (Place *place, gconstpointer data)
{
  /* A socket's path is short. */
  place->dir = g_dir_make_tmp ("mfk-XXXXXX", NULL);
  const struct passwd *me = getpwuid (getuid ());
  g_assert_nonnull (me);
  place->user = g_strdup (me->pw_name);
  place->uid = me->pw_uid;
  place->folder = g_build_filename (place->dir, "passcode", NULL);
  place->memory = g_build_filename (place->dir, "memory", NULL);
  place->tries = (SystemTries) { place->folder, place->memory, "this-start", 1000 };
  if (place->uid == 0)
    return;
  place->keyring = system_keyring_new (place->user, place->dir);
  g_assert_nonnull (place->keyring);
  g_assert_true (g_str_has_prefix (place->keyring->socket, place->dir));
  g_assert_true (g_str_has_prefix (place->keyring->file, place->dir));
  for (guint i = 0; i < 2; i++)
    {
      g_autofree char *folder = g_path_get_dirname (i == 0 ? place->keyring->socket : place->keyring->file);
      g_assert_cmpint (g_mkdir_with_parents (folder, 0700), ==, 0);
    }
}

static void
stop_daemon (Place *place)
{
  if (place->daemon == 0)
    return;
  kill (place->daemon, SIGTERM);
  waitpid (place->daemon, NULL, 0);
  place->daemon = 0;
  g_unlink (place->keyring->socket);
}

static void
tear_down (Place *place, gconstpointer data)
{
  stop_daemon (place);
  if (place->bus != NULL)
    {
      g_test_dbus_down (place->bus);
      g_object_unref (place->bus);
    }
  g_clear_pointer (&place->keyring, system_keyring_free);
  remove_tree (place->dir);
  g_free (place->dir);
  g_free (place->user);
  g_free (place->folder);
  g_free (place->memory);
}

static gboolean
is_root (Place *place)
{
  if (place->uid == 0)
    g_test_skip ("root has no keyring: run it as somebody else");
  return place->uid == 0;
}

/* The stand-in ------------------------------------------------------------------------------ */

typedef struct {
  int fd;
  const unsigned char *answer;
  gsize answer_length;
  GByteArray *got;
} Server;

static gpointer
serve (gpointer data)
{
  Server *server = data;
  int fd = accept (server->fd, NULL, NULL);
  guint8 byte;
  /* The byte, then a length that counts itself. */
  while (read (fd, &byte, 1) == 1)
    {
      g_byte_array_append (server->got, &byte, 1);
      const guint8 *at = server->got->data;
      if (server->got->len >= 5
          && server->got->len == 1 + ((guint) at[1] << 24 | (guint) at[2] << 16 | (guint) at[3] << 8 | at[4]))
        break;
    }
  g_assert_cmpint (write (fd, server->answer, server->answer_length), ==, (gssize) server->answer_length);
  close (fd);
  return NULL;
}

static GThread *
start_server (Place *place, Server *server, const unsigned char *answer, gsize length)
{
  struct sockaddr_un address = { .sun_family = AF_UNIX };
  g_strlcpy (address.sun_path, place->keyring->socket, sizeof address.sun_path);
  g_unlink (address.sun_path);
  server->fd = socket (AF_UNIX, SOCK_STREAM, 0);
  g_assert_cmpint (bind (server->fd, (struct sockaddr *) &address, sizeof address), ==, 0);
  g_assert_cmpint (listen (server->fd, 1), ==, 0);
  server->answer = answer;
  server->answer_length = length;
  server->got = g_byte_array_new ();
  return g_thread_new ("gnome-keyring", serve, server);
}

static void
end_server (Server *server, GThread *thread)
{
  g_thread_join (thread);
  close (server->fd);
}

static void
test_what_is_sent (Place *place, gconstpointer data)
{
  if (is_root (place))
    return;
  static const unsigned char done[] = { 0, 0, 0, 8, 0, 0, 0, 0 };
  static const unsigned char denied[] = { 0, 0, 0, 8, 0, 0, 0, 1 };
  static const unsigned char nonsense[] = { 0, 0, 0, 8, 1, 0, 0, 0 };

  /* Nobody listens, and there is no socket. */
  g_assert_cmpint (system_keyring_open (place->keyring, "key"), ==, SYSTEM_KEYRING_NO_DAEMON);

  Server server;
  GThread *thread = start_server (place, &server, done, sizeof done);
  g_assert_cmpint (system_keyring_open (place->keyring, "key"), ==, SYSTEM_KEYRING_DONE);
  end_server (&server, thread);
  static const unsigned char unlock[] = { 0, 0, 0, 0, 15, 0, 0, 0, 1, 0, 0, 0, 3, 'k', 'e', 'y' };
  g_assert_cmpmem (server.got->data, server.got->len, unlock, sizeof unlock);
  g_byte_array_unref (server.got);

  write_file (place->keyring->file, "as it was");
  thread = start_server (place, &server, denied, sizeof denied);
  g_assert_cmpint (system_keyring_change (place->keyring, "old", "newer", TRUE), ==, SYSTEM_KEYRING_DENIED);
  end_server (&server, thread);
  static const unsigned char change[] = { 0, 0, 0, 0, 24, 0, 0, 0, 2, 0, 0, 0, 3, 'o', 'l', 'd',
                                          0, 0, 0, 5, 'n', 'e', 'w', 'e', 'r' };
  g_assert_cmpmem (server.got->data, server.got->len, change, sizeof change);
  g_byte_array_unref (server.got);
  g_autofree char *copy = NULL;
  g_assert_true (g_file_get_contents (place->keyring->copy, &copy, NULL, NULL));
  g_assert_cmpstr (copy, ==, "as it was");
  system_keyring_forget_copy (place->keyring);
  g_assert_false (g_file_test (place->keyring->copy, G_FILE_TEST_EXISTS));

  /* What makes no sense, and nothing at all. */
  for (guint i = 0; i < 2; i++)
    {
      thread = start_server (place, &server, nonsense, i == 0 ? sizeof nonsense : 0);
      g_assert_cmpint (system_keyring_open (place->keyring, "key"), ==, SYSTEM_KEYRING_FAILED);
      end_server (&server, thread);
      g_byte_array_unref (server.got);
    }
}

static void
test_nobody_elses (void)
{
  g_assert_null (system_keyring_new ("nobody-has-this-name", "/nowhere"));
  g_assert_null (system_keyring_new ("root", "/nowhere"));
  /* Who is not root asks nobody without a folder of their own. */
  if (getuid () != 0)
    g_assert_null (system_keyring_new (getpwuid (getuid ())->pw_name, ""));
}

/* The real one ------------------------------------------------------------------------------ */

static gboolean
start_daemon (Place *place)
{
  g_autofree char *program = g_find_program_in_path ("gnome-keyring-daemon");
  if (program == NULL || g_find_program_in_path ("dbus-daemon") == NULL)
    {
      g_test_skip ("needs gnome-keyring and dbus-daemon");
      return FALSE;
    }
  if (place->bus == NULL)
    {
      place->bus = g_test_dbus_new (G_TEST_DBUS_NONE);
      g_test_dbus_up (place->bus);
    }
  g_autofree char *control = g_path_get_dirname (place->keyring->socket);
  g_autofree char *keyrings = g_path_get_dirname (place->keyring->file);
  g_autofree char *share = g_path_get_dirname (keyrings);
  g_auto (GStrv) environment = g_get_environ ();
  environment = g_environ_setenv (environment, "HOME", place->dir, TRUE);
  environment = g_environ_setenv (environment, "XDG_DATA_HOME", share, TRUE);
  environment = g_environ_setenv (environment, "XDG_RUNTIME_DIR", place->dir, TRUE);
  environment = g_environ_setenv (environment, "DBUS_SESSION_BUS_ADDRESS",
                                  g_test_dbus_get_bus_address (place->bus), TRUE);
  environment = g_environ_unsetenv (environment, "GNOME_KEYRING_CONTROL");
  g_autofree char *option = g_strdup_printf ("--control-directory=%s", control);
  char *command[] = { program, "--foreground", "--components=secrets", option, NULL };
  g_autoptr (GError) error = NULL;
  g_spawn_async (NULL, command, environment, G_SPAWN_DO_NOT_REAP_CHILD | G_SPAWN_STDOUT_TO_DEV_NULL
                 | G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, &place->daemon, &error);
  g_assert_no_error (error);
  for (int i = 0; i < 100 && !g_file_test (place->keyring->socket, G_FILE_TEST_EXISTS); i++)
    g_usleep (G_USEC_PER_SEC / 10);
  g_assert_true (g_file_test (place->keyring->socket, G_FILE_TEST_EXISTS));
  return TRUE;
}

static void
restart (Place *place)
{
  stop_daemon (place);
  g_assert_true (start_daemon (place));
}

static void
assert_open (Place *place, const char *key, SystemKeyringAnswer answer)
{
  g_assert_cmpint (system_keyring_open (place->keyring, key), ==, answer);
}

static void
test_the_real_one (Place *place, gconstpointer data)
{
  if (is_root (place) || !start_daemon (place))
    return;
  /* A first login makes the keyring, with the password. */
  assert_open (place, "horse", SYSTEM_KEYRING_DONE);
  g_assert_true (g_file_test (place->keyring->file, G_FILE_TEST_EXISTS));
  restart (place);
  assert_open (place, "wrong", SYSTEM_KEYRING_DENIED);

  /* A passcode is set: both open it from now on, by way of the key. */
  g_autoptr (GError) error = NULL;
  system_keyring_share (place->keyring, &place->tries, place->user, "horse", "123456", &error);
  g_assert_no_error (error);
  g_assert_true (g_file_test (place->keyring->copy, G_FILE_TEST_EXISTS));
  restart (place);
  assert_open (place, "horse", SYSTEM_KEYRING_DENIED);
  assert_open (place, "123456", SYSTEM_KEYRING_DENIED);
  system_autokey char *key = system_keys_open (&place->tries, place->user, place->uid, SYSTEM_TRIES_PASSCODE,
                                               "123456");
  g_assert_nonnull (key);
  assert_open (place, key, SYSTEM_KEYRING_DONE);
  /* It is asked again once it is open. */
  assert_open (place, "horse", SYSTEM_KEYRING_DENIED);

  /* Another passcode: the key stays. */
  system_keyring_share (place->keyring, &place->tries, place->user, "horse", "654321", &error);
  g_assert_no_error (error);
  system_autokey char *same = system_keys_open (&place->tries, place->user, place->uid, SYSTEM_TRIES_PASSCODE,
                                                "654321");
  g_assert_cmpstr (same, ==, key);
  system_autokey char *by_password = system_keys_open (&place->tries, place->user, place->uid, SYSTEM_TRIES_PASSWORD,
                                                       "horse");
  g_assert_cmpstr (by_password, ==, key);

  /* The copy from before opens with the password, should all else fail. */
  restart (place);
  g_autofree char *now = NULL;
  g_autofree char *before = NULL;
  gsize now_length, before_length;
  g_assert_true (g_file_get_contents (place->keyring->file, &now, &now_length, NULL));
  g_assert_true (g_file_get_contents (place->keyring->copy, &before, &before_length, NULL));
  stop_daemon (place);
  g_assert_true (g_file_set_contents (place->keyring->file, before, (gssize) before_length, NULL));
  g_assert_true (start_daemon (place));
  assert_open (place, "horse", SYSTEM_KEYRING_DONE);
  stop_daemon (place);
  g_assert_true (g_file_set_contents (place->keyring->file, now, (gssize) now_length, NULL));
  g_assert_true (start_daemon (place));

  /* It is removed, with the keyring closed: the password opens it again. */
  system_keyring_unshare (place->keyring, &place->tries, place->user, "horse", &error);
  g_assert_no_error (error);
  g_assert_false (system_keys_kept (&place->tries, place->user, place->uid));
  g_assert_false (g_file_test (place->keyring->copy, G_FILE_TEST_EXISTS));
  restart (place);
  assert_open (place, key, SYSTEM_KEYRING_DENIED);
  assert_open (place, "horse", SYSTEM_KEYRING_DONE);
}

static void
test_a_password_of_its_own (Place *place, gconstpointer data)
{
  if (is_root (place) || !start_daemon (place))
    return;
  /* Somebody gave their saved passwords another one: they stay as they are. */
  assert_open (place, "another", SYSTEM_KEYRING_DONE);
  restart (place);
  g_autoptr (GError) error = NULL;
  g_assert_false (system_keyring_share (place->keyring, &place->tries, place->user, "horse", "123456", &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED);
  g_assert_false (system_keys_kept (&place->tries, place->user, place->uid));
  g_assert_false (g_file_test (place->keyring->copy, G_FILE_TEST_EXISTS));
  assert_open (place, "another", SYSTEM_KEYRING_DONE);

  /* Nor without gnome-keyring. */
  stop_daemon (place);
  g_clear_error (&error);
  g_assert_false (system_keyring_share (place->keyring, &place->tries, place->user, "another", "123456", &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED);
  g_assert_false (system_keys_kept (&place->tries, place->user, place->uid));
}

static void
test_a_password_that_was_changed (Place *place, gconstpointer data)
{
  if (is_root (place) || !start_daemon (place))
    return;
  assert_open (place, "old", SYSTEM_KEYRING_DONE);
  g_autoptr (GError) error = NULL;
  system_keyring_share (place->keyring, &place->tries, place->user, "old", "123456", &error);
  g_assert_no_error (error);
  /* After a login with neither, a new one cannot open it, and it stays. */
  system_keys_forget (&place->tries, place->uid);
  g_assert_false (system_keyring_share (place->keyring, &place->tries, place->user, "new", "654321", &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED);
  g_clear_error (&error);
  system_autokey char *key = system_keys_open (&place->tries, place->user, place->uid, SYSTEM_TRIES_PASSWORD, "old");
  g_assert_nonnull (key);
  /* While the key is known it can. */
  system_keys_remember (&place->tries, place->uid, key);
  system_keyring_share (place->keyring, &place->tries, place->user, "new", "654321", &error);
  g_assert_no_error (error);
  restart (place);
  assert_open (place, key, SYSTEM_KEYRING_DONE);
  system_keyring_unshare (place->keyring, &place->tries, place->user, "new", &error);
  g_assert_no_error (error);
  restart (place);
  assert_open (place, "new", SYSTEM_KEYRING_DONE);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/keyring/what-is-sent", Place, NULL, set_up, test_what_is_sent, tear_down);
  g_test_add_func ("/keyring/nobody-elses", test_nobody_elses);
  g_test_add ("/keyring/the-real-one", Place, NULL, set_up, test_the_real_one, tear_down);
  g_test_add ("/keyring/a-password-of-its-own", Place, NULL, set_up, test_a_password_of_its_own, tear_down);
  g_test_add ("/keyring/a-password-that-was-changed", Place, NULL, set_up, test_a_password_that_was_changed, tear_down);
  return g_test_run ();
}
