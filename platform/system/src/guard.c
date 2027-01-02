#include "guard.h"

#include <gio/gio.h>

#include <stdio.h>
#include <string.h>

/* A new one takes the place of the oldest: somebody who keeps trying does not
 * fill the memory. */
#define MOST_WARNINGS 20
#define MOST_KNOWN 500

struct _Guard {
  char *file;
  GuardNeighbour neighbour;
  gpointer data;
  GPtrArray *known; /* "key SHA256:…", "device aa:bb:…", "address 192.0.2.1" */
  gboolean is_new;
  GArray *tries; /* when each wrong password was, gint64 */
  GPtrArray *warnings;
  guint64 last_id;
};

/* The lock screen asks it about passcodes; at the login screen a wrong one
 * counts as a wrong password. */
#define PASSCODES "/usr/libexec/mfruitos-system"

static const char *const programs[] = {
  "/usr/lib/openssh/sshd-session",
  "/usr/lib/openssh/sshd-auth",
  "/usr/sbin/sshd",
  "/usr/bin/sudo",
  "/usr/bin/su",
  "/usr/bin/login",
  "/usr/sbin/greetd",
  "/usr/bin/mfruit-lock",
  "/usr/lib/polkit-1/polkit-agent-helper-1",
  PASSCODES,
  NULL,
};

static void
warning_free (gpointer data)
{
  GuardWarning *warning = data;
  g_free (warning->who);
  g_free (warning->from);
  g_free (warning);
}

Guard *
guard_new (const char *known, GuardNeighbour neighbour, gpointer data)
{
  Guard *guard = g_new0 (Guard, 1);
  guard->file = g_strdup (known);
  guard->neighbour = neighbour;
  guard->data = data;
  guard->known = g_ptr_array_new_with_free_func (g_free);
  guard->tries = g_array_new (FALSE, FALSE, sizeof (gint64));
  guard->warnings = g_ptr_array_new_with_free_func (warning_free);

  g_autofree char *text = NULL;
  g_autoptr (GError) error = NULL;
  if (g_file_get_contents (known, &text, NULL, &error))
    {
      g_auto (GStrv) lines = g_strsplit (text, "\n", -1);
      for (char **line = lines; *line != NULL; line++)
        if (**line != '\0' && **line != '#')
          g_ptr_array_add (guard->known, g_strdup (*line));
    }
  else if (g_error_matches (error, G_FILE_ERROR, G_FILE_ERROR_NOENT))
    guard->is_new = TRUE;
  else
    g_warning ("cannot read %s: %s", known, error->message);
  return guard;
}

void
guard_free (Guard *guard)
{
  if (guard == NULL)
    return;
  g_free (guard->file);
  g_ptr_array_unref (guard->known);
  g_array_unref (guard->tries);
  g_ptr_array_unref (guard->warnings);
  g_free (guard);
}

gboolean
guard_is_new (Guard *guard)
{
  return guard->is_new;
}

const char *const *
guard_programs (void)
{
  return programs;
}

GPtrArray *
guard_warnings (Guard *guard)
{
  return guard->warnings;
}

void
guard_keep (Guard *guard)
{
  g_autoptr (GString) text = g_string_new ("# The devices that have logged in to this computer over SSH"
                                           " (mfruitos-light).\n");
  for (guint i = 0; i < guard->known->len; i++)
    g_string_append_printf (text, "%s\n", (const char *) g_ptr_array_index (guard->known, i));
  g_autoptr (GError) error = NULL;
  /* Flushed: some people switch off at the power. */
  if (!g_file_set_contents_full (guard->file, text->str, (gssize) text->len,
                                 G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, 0600, &error))
    g_warning ("cannot keep %s: %s", guard->file, error->message);
  guard->is_new = FALSE;
}

static void
warn (Guard *guard, GuardKind kind, gint64 when, const char *who, const char *from)
{
  if (guard->warnings->len >= MOST_WARNINGS)
    g_ptr_array_remove_index (guard->warnings, 0);
  GuardWarning *warning = g_new0 (GuardWarning, 1);
  warning->id = ++guard->last_id;
  warning->kind = kind;
  warning->when = when;
  warning->who = g_utf8_make_valid (who, -1);
  warning->from = g_utf8_make_valid (from, -1);
  g_ptr_array_add (guard->warnings, warning);
}

gboolean
guard_dismiss (Guard *guard, guint64 id)
{
  for (guint i = 0; i < guard->warnings->len; i++)
    if (((GuardWarning *) g_ptr_array_index (guard->warnings, i))->id == id)
      {
        g_ptr_array_remove_index (guard->warnings, i);
        return TRUE;
      }
  return FALSE;
}

static gboolean
is_known (Guard *guard, const char *device)
{
  return g_ptr_array_find_with_equal_func (guard->known, device, g_str_equal, NULL);
}

static gboolean
logged_in (Guard *guard, const char *who, const char *from, const char *key, gint64 when, gboolean learning)
{
  g_autoptr (GInetAddress) address = g_inet_address_new_from_string (from);
  if (address != NULL && g_inet_address_get_is_loopback (address))
    return FALSE;
  /* A key is the device's own. Without one, the network's hardware address
   * is, and far away there is only the address. */
  g_autofree char *device = NULL;
  g_autofree char *by_address = g_strconcat ("address ", from, NULL);
  if (key != NULL)
    device = g_strconcat ("key ", key, NULL);
  else
    {
      g_autofree char *hardware = guard->neighbour != NULL ? guard->neighbour (from, guard->data) : NULL;
      device = hardware != NULL ? g_strconcat ("device ", hardware, NULL) : g_strdup (by_address);
    }
  if (is_known (guard, device))
    return FALSE;
  if (guard->known->len >= MOST_KNOWN)
    g_ptr_array_remove_index (guard->known, 0);
  g_ptr_array_add (guard->known, g_steal_pointer (&device));
  guard_keep (guard);
  if (learning)
    return FALSE;
  warn (guard, GUARD_NEW_DEVICE, when, who, from);
  return TRUE;
}

static gboolean
wrong (Guard *guard, guint count, const char *who, const char *from, gint64 when)
{
  while (guard->tries->len > 0 && g_array_index (guard->tries, gint64, 0) <= when - GUARD_SECONDS)
    g_array_remove_index (guard->tries, 0);
  for (guint i = 0; i < MIN (count, GUARD_TRIES); i++)
    g_array_append_val (guard->tries, when);
  if (guard->tries->len < GUARD_TRIES)
    return FALSE;
  g_array_set_size (guard->tries, 0);
  /* One that is there already says so: somebody who goes on trying does not
   * bring a notification every five times. */
  for (guint i = 0; i < guard->warnings->len; i++)
    if (((GuardWarning *) g_ptr_array_index (guard->warnings, i))->kind == GUARD_PASSWORDS)
      return FALSE;
  warn (guard, GUARD_PASSWORDS, when, who, from);
  return TRUE;
}

/* The word after `name`, or "". */
static char *
value_of (const char *message, const char *name)
{
  const char *at = strstr (message, name);
  return at == NULL ? g_strdup ("") : g_strndup (at + strlen (name), strcspn (at + strlen (name), " "));
}

gboolean
guard_entry (Guard *guard, const char *program, const char *message, gint64 when, gboolean learning)
{
  if (program == NULL || message == NULL || !g_strv_contains (programs, program))
    return FALSE;
  g_autoptr (GMatchInfo) match = NULL;

  if (strstr (program, "sshd") != NULL)
    {
      /* A name can hold anything, " from " too: the last address counts. */
      static GRegex *accepted, *failed;
      if (accepted == NULL)
        {
          accepted = g_regex_new ("^Accepted (\\S+) for (.*) from (\\S+) port \\d+ ssh2(?:: .*?(SHA256:\\S+))?", 0, 0, NULL);
          failed = g_regex_new ("^(?:message repeated (\\d+) times: \\[ )?Failed (?:password|keyboard-interactive\\S*) for "
                                "(?:invalid user )?(.*) from (\\S+) port \\d+", 0, 0, NULL);
        }
      if (g_regex_match (accepted, message, 0, &match))
        {
          g_autofree char *who = g_match_info_fetch (match, 2);
          g_autofree char *from = g_match_info_fetch (match, 3);
          g_autofree char *key = g_match_info_fetch (match, 4);
          return logged_in (guard, who, from, key != NULL && *key != '\0' ? key : NULL, when, learning);
        }
      g_clear_pointer (&match, g_match_info_free);
      /* Its PAM messages tell of the same tries once more. */
      if (learning || !g_regex_match (failed, message, 0, &match))
        return FALSE;
      g_autofree char *times = g_match_info_fetch (match, 1);
      g_autofree char *who = g_match_info_fetch (match, 2);
      g_autofree char *from = g_match_info_fetch (match, 3);
      const guint count = times != NULL && *times != '\0' ? (guint) g_ascii_strtoull (times, NULL, 10) : 1;
      return wrong (guard, MAX (count, 1), who, from, when);
    }

  /* "pam_unix(sudo:auth): authentication failure; logname=… user=…" for the
   * first, and "PAM 2 more authentication failures; …" for the rest. */
  if (learning)
    return FALSE;
  if (g_str_equal (program, PASSCODES))
    {
      const char *of = "the passcode of ", *is_wrong = ": a wrong one";
      if (!g_str_has_prefix (message, of) || !g_str_has_suffix (message, is_wrong))
        return FALSE;
      g_autofree char *whose = g_strndup (message + strlen (of), strlen (message) - strlen (of) - strlen (is_wrong));
      return wrong (guard, 1, whose, "", when);
    }
  guint count = 0;
  const char *more = strstr (message, "PAM ");
  if (strstr (message, "pam_unix(") != NULL && strstr (message, "authentication failure;") != NULL)
    count = 1;
  else if (more != NULL && strstr (more, " more authentication failure") != NULL)
    count = (guint) g_ascii_strtoull (more + 4, NULL, 10);
  if (count == 0)
    return FALSE;
  g_autofree char *who = value_of (message, " user=");
  return wrong (guard, count, who, "", when);
}

char *
guard_arp (const char *file, const char *address)
{
  g_autofree char *text = NULL;
  if (!g_file_get_contents (file, &text, NULL, NULL))
    return NULL;
  g_auto (GStrv) lines = g_strsplit (text, "\n", -1);
  for (char **line = lines; *line != NULL; line++)
    {
      char ip[64], hardware[64];
      if (sscanf (*line, "%63s %*s %*s %63s", ip, hardware) == 2 && g_str_equal (ip, address)
          && !g_str_equal (hardware, "00:00:00:00:00:00"))
        return g_ascii_strdown (hardware, -1);
    }
  return NULL;
}
