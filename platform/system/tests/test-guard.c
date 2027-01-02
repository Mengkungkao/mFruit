/* What counts as a warning in the computer's log, and what does not. */
#include "guard.h"
#include "helpers.h"

#define SSHD "/usr/lib/openssh/sshd-session"
#define SUDO "/usr/bin/sudo"
#define KEY "Accepted publickey for mfruit from 192.0.2.218 port 50000 ssh2: ED25519 SHA256:abc+/1"
#define WRONG "Failed password for mfruit from 192.0.2.9 port 4711 ssh2"
#define PAM "pam_unix(sudo:auth): authentication failure; logname=mfruit uid=1000 euid=0 tty=/dev/pts/0 ruser=mfruit rhost=  user=mfruit"

typedef struct {
  char *dir;
  char *known;
  const char *hardware;
  Guard *guard;
} Place;

static char *
neighbour (const char *address, gpointer data)
{
  return g_strdup (((Place *) data)->hardware);
}

static void
set_up (Place *f, gconstpointer data)
{
  f->dir = g_dir_make_tmp ("guard-XXXXXX", NULL);
  f->known = g_build_filename (f->dir, "known", NULL);
  f->guard = guard_new (f->known, neighbour, f);
}

static void
tear_down (Place *f, gconstpointer data)
{
  guard_free (f->guard);
  remove_tree (f->dir);
  g_free (f->known);
  g_free (f->dir);
}

static const GuardWarning *
last (Place *f)
{
  GPtrArray *all = guard_warnings (f->guard);
  g_assert_cmpuint (all->len, >, 0);
  return g_ptr_array_index (all, all->len - 1);
}

static void
test_new_device (Place *f, gconstpointer data)
{
  g_assert_true (guard_is_new (f->guard));
  /* Those that logged in before it was here belong here. */
  g_assert_false (guard_entry (f->guard, SSHD, KEY, 100, TRUE));
  g_assert_false (guard_entry (f->guard, SSHD, KEY, 200, FALSE));
  g_assert_cmpuint (guard_warnings (f->guard)->len, ==, 0);
  /* Another key from the same address is another device. */
  g_assert_true (guard_entry (f->guard, SSHD, "Accepted publickey for mfruit from 192.0.2.218 port 1 ssh2: RSA SHA256:other",
                              300, FALSE));
  g_assert_cmpint (last (f)->kind, ==, GUARD_NEW_DEVICE);
  g_assert_cmpstr (last (f)->who, ==, "mfruit");
  g_assert_cmpstr (last (f)->from, ==, "192.0.2.218");
  g_assert_cmpint (last (f)->when, ==, 300);
  /* Once for each, also after the computer starts again. */
  g_assert_false (guard_entry (f->guard, SSHD, "Accepted publickey for mfruit from 10.0.0.1 port 1 ssh2: RSA SHA256:other",
                               400, FALSE));
  g_autoptr (Guard) again = guard_new (f->known, neighbour, f);
  g_assert_false (guard_is_new (again));
  g_assert_false (guard_entry (again, SSHD, KEY, 500, FALSE));
  struct stat about;
  g_assert_cmpint (g_stat (f->known, &about), ==, 0);
  g_assert_cmpint (about.st_mode & 0777, ==, 0600);
}

static void
test_new_device_with_a_password (Place *f, gconstpointer data)
{
  f->hardware = "aa:bb:cc:dd:ee:ff";
  g_assert_true (guard_entry (f->guard, SSHD, "Accepted password for mfruit from 192.0.2.9 port 1 ssh2", 1, FALSE));
  /* The router gave it another address. */
  g_assert_false (guard_entry (f->guard, SSHD, "Accepted password for mfruit from 192.0.2.44 port 1 ssh2", 2, FALSE));
  /* And its old one to another device. */
  f->hardware = "11:22:33:44:55:66";
  g_assert_true (guard_entry (f->guard, SSHD, "Accepted password for mfruit from 192.0.2.9 port 1 ssh2", 3, FALSE));
  /* Far away there is only the address. */
  f->hardware = NULL;
  g_assert_true (guard_entry (f->guard, SSHD, "Accepted password for mfruit from 203.0.113.7 port 1 ssh2", 4, FALSE));
  g_assert_false (guard_entry (f->guard, SSHD, "Accepted password for mfruit from 203.0.113.7 port 1 ssh2", 5, FALSE));
  /* The computer itself. */
  g_assert_false (guard_entry (f->guard, SSHD, "Accepted password for mfruit from ::1 port 1 ssh2", 6, FALSE));
  g_assert_false (guard_entry (f->guard, SSHD, "Accepted password for mfruit from 127.0.0.1 port 1 ssh2", 7, FALSE));
}

static void
test_wrong_passwords (Place *f, gconstpointer data)
{
  for (int i = 0; i < 4; i++)
    g_assert_false (guard_entry (f->guard, SSHD, WRONG, 1000 + i, FALSE));
  /* sshd's PAM tells of the same tries. */
  g_assert_false (guard_entry (f->guard, SSHD,
                               "pam_unix(sshd:auth): authentication failure; logname= uid=0 user=mfruit", 1004, FALSE));
  g_assert_true (guard_entry (f->guard, SSHD, "Failed password for invalid user admin from 192.0.2.9 port 1 ssh2", 1005,
                              FALSE));
  g_assert_cmpint (last (f)->kind, ==, GUARD_PASSWORDS);
  g_assert_cmpstr (last (f)->who, ==, "admin");
  g_assert_cmpstr (last (f)->from, ==, "192.0.2.9");
  /* One warning however long they go on, and another once it was put away. */
  for (int i = 0; i < 20; i++)
    g_assert_false (guard_entry (f->guard, SSHD, WRONG, 1010 + i, FALSE));
  g_assert_cmpuint (guard_warnings (f->guard)->len, ==, 1);
  const guint64 id = last (f)->id;
  g_assert_true (guard_dismiss (f->guard, id));
  g_assert_false (guard_dismiss (f->guard, id));
  for (int i = 0; i < 4; i++)
    g_assert_false (guard_entry (f->guard, SSHD, WRONG, 1040 + i, FALSE));
  g_assert_true (guard_entry (f->guard, SSHD, WRONG, 1045, FALSE));
  g_assert_cmpuint (last (f)->id, >, id);
}

static void
test_slow_or_few (Place *f, gconstpointer data)
{
  /* A person who mistypes now and then. */
  for (int i = 0; i < 20; i++)
    g_assert_false (guard_entry (f->guard, SUDO, PAM, 1000 + i * 151, FALSE));
}

static void
test_passcodes (Place *f, gconstpointer data)
{
  const char *system = "/usr/libexec/mfruitos-system";
  g_assert_false (guard_entry (f->guard, system, "the passcode of mfruit: the password is needed", 1, FALSE));
  for (int i = 0; i < 4; i++)
    g_assert_false (guard_entry (f->guard, system, "the passcode of mfruit: a wrong one", 2 + i, FALSE));
  g_assert_false (guard_entry (f->guard, "/usr/bin/mfruit-lock", "the passcode of mfruit: a wrong one", 7, FALSE));
  g_assert_true (guard_entry (f->guard, system, "the passcode of mfruit: a wrong one", 8, FALSE));
  g_assert_cmpstr (last (f)->who, ==, "mfruit");
}

static void
test_at_the_computer (Place *f, gconstpointer data)
{
  /* sudo: three tries in a row, twice. */
  const char *more = "pam_unix(sudo:auth): PAM 2 more authentication failures; logname= uid=1000 user=mfruit";
  g_assert_false (guard_entry (f->guard, SUDO, PAM, 1, FALSE));
  g_assert_false (guard_entry (f->guard, SUDO, "PAM 2 more authentication failures; logname= uid=1000 user=mfruit", 2, FALSE));
  g_assert_false (guard_entry (f->guard, "/usr/bin/mfruit-lock",
                               "pam_unix(mfruitos-lock:auth): authentication failure; logname= uid=1000 user=mfruit", 3, FALSE));
  g_assert_true (guard_entry (f->guard, SUDO, more, 4, FALSE));
  g_assert_cmpstr (last (f)->who, ==, "mfruit");
  g_assert_cmpstr (last (f)->from, ==, "");
}

static void
test_other_programs_do_not_count (Place *f, gconstpointer data)
{
  for (int i = 0; i < 10; i++)
    {
      g_assert_false (guard_entry (f->guard, "/usr/bin/logger", WRONG, 1, FALSE));
      g_assert_false (guard_entry (f->guard, NULL, KEY, 1, FALSE));
      g_assert_false (guard_entry (f->guard, SSHD, "Connection closed by 192.0.2.9 port 1 [preauth]", 1, FALSE));
      g_assert_false (guard_entry (f->guard, SSHD, "Failed publickey for mfruit from 192.0.2.9 port 1 ssh2: RSA SHA256:x", 1,
                                   FALSE));
      g_assert_false (guard_entry (f->guard, SUDO, "  mfruit : TTY=pts/0 ; COMMAND=/usr/bin/true", 1, FALSE));
    }
  /* A name that looks like an address does not hide the real one. */
  for (int i = 0; i < 5; i++)
    guard_entry (f->guard, SSHD, "Failed password for invalid user x from 1.1.1.1 port 2 from 192.0.2.9 port 1 ssh2", 2, FALSE);
  g_assert_cmpstr (last (f)->from, ==, "192.0.2.9");
}

static void
test_arp (Place *f, gconstpointer data)
{
  g_autofree char *file = g_build_filename (f->dir, "arp", NULL);
  write_file (file, "IP address       HW type     Flags       HW address            Mask     Device\n"
                    "192.0.2.1      0x1         0x2         AA:bb:cc:00:11:22     *        wlan0\n"
                    "192.0.2.5      0x1         0x0         00:00:00:00:00:00     *        wlan0\n");
  g_autofree char *there = guard_arp (file, "192.0.2.1");
  g_assert_cmpstr (there, ==, "aa:bb:cc:00:11:22");
  g_assert_null (guard_arp (file, "192.0.2.5"));
  g_assert_null (guard_arp (file, "192.0.2.11"));
  g_assert_null (guard_arp ("/nowhere", "192.0.2.1"));
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
#define TEST(name) g_test_add ("/guard/" #name, Place, NULL, set_up, test_##name, tear_down)
  TEST (new_device);
  TEST (new_device_with_a_password);
  TEST (wrong_passwords);
  TEST (slow_or_few);
  TEST (at_the_computer);
  TEST (passcodes);
  TEST (other_programs_do_not_count);
  TEST (arp);
  return g_test_run ();
}
