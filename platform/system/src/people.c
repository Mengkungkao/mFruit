#include "people.h"

#include "boot.h"
#include "keys.h"
#include "passcode.h"
#include "raspi.h"

#include <crypt.h>
#include <fcntl.h>
#include <grp.h>
#include <pwd.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define ACCOUNTS "org.freedesktop.Accounts"
#define ACCOUNTS_PATH "/org/freedesktop/Accounts"

#define LOGIN_LENGTH 32
#define NAME_LENGTH 64
#define PASSWORD_LENGTH 6

#define ADMINISTRATORS "sudo"

/* What is connected to the computer, for everybody who uses it. Not input:
 * who is in it can read what others type. */
static const char *const DEVICES[] = { "dialout", "cdrom", "audio", "video", "plugdev", "games", "users", "render",
                                       "netdev", "gpio", "i2c", "spi", NULL };
/* And an administrator's, beside sudo: the logs and the printers. */
static const char *const ADMINISTRATION[] = { "adm", "lpadmin", NULL };

static gboolean
invalid (GError **error, const char *message)
{
  g_set_error_literal (error, SYSTEM_ERROR, SYSTEM_ERROR_INVALID, message);
  return FALSE;
}

static gboolean
failed (GError **error, const char *what)
{
  int code = errno;
  g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "cannot %s: %s", what, g_strerror (code));
  return FALSE;
}

/* Reading ---------------------------------------------------------------------------- */

static void
person_free (gpointer data)
{
  SystemPerson *person = data;
  g_free (person->name);
  g_free (person->real_name);
  g_free (person->home);
  g_free (person);
}

/* Each group's members, by its name. */
static GHashTable *
read_groups (const SystemConfig *config, GError **error)
{
  FILE *file = fopen (config->group, "re");
  if (file == NULL)
    {
      failed (error, "read the groups");
      return NULL;
    }
  GHashTable *groups = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, (GDestroyNotify) g_strfreev);
  gsize size = 1 << 20;
  g_autofree char *buffer = g_malloc (size);
  struct group entry, *group;
  while (fgetgrent_r (file, &entry, buffer, size, &group) == 0)
    g_hash_table_insert (groups, g_strdup (group->gr_name), g_strdupv (group->gr_mem));
  fclose (file);
  return groups;
}

static gboolean
member (GHashTable *groups, const char *group, const char *name)
{
  char **members = g_hash_table_lookup (groups, group);
  return members != NULL && g_strv_contains ((const char * const *) members, name);
}

static int
by_number (gconstpointer a, gconstpointer b)
{
  const SystemPerson *const *one = a;
  const SystemPerson *const *other = b;
  return ((*one)->uid > (*other)->uid) - ((*one)->uid < (*other)->uid);
}

GPtrArray *
system_people_read (const SystemConfig *config, GError **error)
{
  g_autoptr (GHashTable) groups = read_groups (config, error);
  if (groups == NULL)
    return NULL;
  FILE *file = fopen (config->passwd, "re");
  if (file == NULL)
    {
      failed (error, "read the people");
      return NULL;
    }
  GPtrArray *people = g_ptr_array_new_with_free_func (person_free);
  char buffer[4096];
  struct passwd entry, *found;
  while (fgetpwent_r (file, &entry, buffer, sizeof buffer, &found) == 0)
    {
      if (!system_boot_logs_in (found))
        continue;
      SystemPerson *person = g_new0 (SystemPerson, 1);
      person->uid = found->pw_uid;
      person->name = g_strdup (found->pw_name);
      /* The first of the comma's parts; the others are telephones. */
      g_autofree char *seen = g_strndup (found->pw_gecos, strcspn (found->pw_gecos, ","));
      person->real_name = g_utf8_make_valid (seen, -1);
      person->home = g_strdup (found->pw_dir);
      person->administrator = member (groups, ADMINISTRATORS, person->name);
      g_ptr_array_add (people, person);
    }
  fclose (file);
  g_ptr_array_sort (people, by_number);
  return people;
}

static GVariant *
ask (const SystemConfig *config, const char *service, const char *path, const char *interface, const char *method,
     GVariant *parameters, const GVariantType *type, GError **error)
{
  g_autoptr (GVariant) given = parameters != NULL ? g_variant_ref_sink (parameters) : NULL;
  if (config->bus == NULL)
    {
      g_set_error_literal (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "not on the system bus");
      return NULL;
    }
  g_autoptr (GError) refused = NULL;
  /* Deleting many files takes as long as it takes. */
  GVariant *answer = g_dbus_connection_call_sync (config->bus, service, path, interface, method, given, type,
                                                  G_DBUS_CALL_FLAGS_NONE, G_MAXINT, NULL, &refused);
  if (answer == NULL)
    {
      g_dbus_error_strip_remote_error (refused);
      g_set_error_literal (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, refused->message);
    }
  return answer;
}

/* The numbers of who is logged in, or NULL when nobody can tell. */
static GHashTable *
logged_in (const SystemConfig *config, GError **error)
{
  g_autoptr (GVariant) answer = ask (config, "org.freedesktop.login1", "/org/freedesktop/login1",
                                     "org.freedesktop.login1.Manager", "ListUsers", NULL,
                                     G_VARIANT_TYPE ("(a(uso))"), error);
  if (answer == NULL)
    return NULL;
  GHashTable *numbers = g_hash_table_new (NULL, NULL);
  g_autoptr (GVariantIter) iter = NULL;
  guint uid;
  g_variant_get (answer, "(a(uso))", &iter);
  while (g_variant_iter_next (iter, "(uso)", &uid, NULL, NULL))
    g_hash_table_add (numbers, GUINT_TO_POINTER (uid));
  return numbers;
}

GVariant *
system_people_list (const SystemConfig *config, GError **error)
{
  g_autoptr (GPtrArray) people = system_people_read (config, error);
  if (people == NULL)
    return NULL;
  g_autoptr (GError) unknown = NULL;
  g_autoptr (GHashTable) here = logged_in (config, &unknown);
  if (here == NULL)
    g_warning ("cannot tell who is logged in: %s", unknown->message);
  GVariantBuilder list;
  g_variant_builder_init (&list, G_VARIANT_TYPE ("a(ussbb)"));
  for (guint i = 0; i < people->len; i++)
    {
      const SystemPerson *person = people->pdata[i];
      g_variant_builder_add (&list, "(ussbb)", person->uid, person->name, person->real_name, person->administrator,
                             here != NULL && g_hash_table_contains (here, GUINT_TO_POINTER (person->uid)));
    }
  return g_variant_ref_sink (g_variant_builder_end (&list));
}

/* Checking --------------------------------------------------------------------------- */

gboolean
system_people_login_valid (const char *login)
{
  gsize length = strlen (login);
  return length > 0 && length <= LOGIN_LENGTH && g_ascii_islower (*login)
         && strspn (login, G_CSET_a_2_z G_CSET_DIGITS "-_") == length;
}

static gboolean
printable (const char *text)
{
  if (!g_utf8_validate (text, -1, NULL))
    return FALSE;
  for (const char *c = text; *c != '\0'; c = g_utf8_next_char (c))
    if (g_unichar_iscntrl (g_utf8_get_char (c)))
      return FALSE;
  return TRUE;
}

gboolean
system_people_name_valid (const char *name)
{
  if (!printable (name) || strpbrk (name, ",:") != NULL || g_utf8_strlen (name, -1) > NAME_LENGTH)
    return FALSE;
  g_autofree char *stripped = g_strstrip (g_strdup (name));
  return *stripped != '\0';
}

gboolean
system_people_password_valid (const char *password)
{
  return printable (password) && g_utf8_strlen (password, -1) >= PASSWORD_LENGTH;
}

static const SystemPerson *
find (GPtrArray *people, guint uid)
{
  for (guint i = 0; i < people->len; i++)
    if (((const SystemPerson *) people->pdata[i])->uid == uid)
      return people->pdata[i];
  return NULL;
}

static gboolean
check_login (const SystemConfig *config, const char *login, GError **error)
{
  if (!system_people_login_valid (login))
    return invalid (error, "a login name is small letters, digits, - and _, and starts with a letter");
  /* The system's own names too, and the groups': each person has one. */
  g_autoptr (GHashTable) groups = read_groups (config, error);
  if (groups == NULL)
    return FALSE;
  gboolean taken = g_hash_table_contains (groups, login);
  FILE *file = fopen (config->passwd, "re");
  if (file == NULL)
    return failed (error, "read the people");
  char buffer[4096];
  struct passwd entry, *found;
  while (!taken && fgetpwent_r (file, &entry, buffer, sizeof buffer, &found) == 0)
    taken = g_str_equal (found->pw_name, login);
  fclose (file);
  if (taken)
    {
      g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_INVALID, "the login name %s is taken", login);
      return FALSE;
    }
  g_autofree char *home = g_build_filename ("/home", login, NULL);
  g_autofree char *path = system_config_path (config, home);
  struct stat there;
  if (lstat (path, &there) == 0)
    {
      g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_INVALID, "there is already a folder %s", home);
      return FALSE;
    }
  return TRUE;
}

static gboolean
check_password (const char *password, GError **error)
{
  return system_people_password_valid (password) || invalid (error, "a password has six characters or more");
}

static gboolean
check_name (const char *name, GError **error)
{
  return system_people_name_valid (name)
         || invalid (error, "a name has up to 64 characters, and no commas or colons");
}

/* Somebody else administers too. */
static gboolean
check_administrators (GPtrArray *people, const SystemPerson *person, GError **error)
{
  if (!person->administrator)
    return TRUE;
  for (guint i = 0; i < people->len; i++)
    {
      const SystemPerson *other = people->pdata[i];
      if (other != person && other->administrator)
        return TRUE;
    }
  return invalid (error, "the computer needs an administrator, and this is the only one");
}

static gboolean
check_deletion (const SystemConfig *config, guint caller, GPtrArray *people, const SystemPerson *person,
                GError **error)
{
  if (person->uid == caller)
    return invalid (error, "you cannot delete yourself");
  g_autoptr (GHashTable) here = logged_in (config, error);
  if (here == NULL)
    return FALSE;
  if (g_hash_table_contains (here, GUINT_TO_POINTER (person->uid)))
    {
      g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_INVALID, "%s is logged in", person->name);
      return FALSE;
    }
  return check_administrators (people, person, error);
}

gboolean
system_people_check (const SystemConfig *config, guint caller, const SystemPeopleChange *change, GError **error)
{
  if (change->kind == SYSTEM_PEOPLE_ADD)
    return check_login (config, change->login, error) && check_name (change->name, error)
           && check_password (change->password, error);
  g_autoptr (GPtrArray) people = system_people_read (config, error);
  if (people == NULL)
    return FALSE;
  const SystemPerson *person = find (people, change->uid);
  if (person == NULL)
    return invalid (error, "there is no such person");
  switch (change->kind)
    {
    case SYSTEM_PEOPLE_SET_NAME:
      return check_name (change->name, error);
    case SYSTEM_PEOPLE_SET_ADMINISTRATOR:
      return change->administrator || check_administrators (people, person, error);
    case SYSTEM_PEOPLE_SET_PASSWORD:
      if (person->uid == caller)
        return invalid (error, "your own password is changed with the old one");
      return check_password (change->password, error);
    case SYSTEM_PEOPLE_DELETE:
      return check_deletion (config, caller, people, person, error);
    case SYSTEM_PEOPLE_ADD:
      break;
    }
  g_return_val_if_reached (FALSE);
}

/* Changing ---------------------------------------------------------------------------- */

/* Whom AccountsService has at this path: a login name, or NULL. */
static char *
account_name (const SystemConfig *config, const char *path)
{
  g_autoptr (GVariant) answer = ask (config, ACCOUNTS, path, "org.freedesktop.DBus.Properties", "Get",
                                     g_variant_new ("(ss)", ACCOUNTS ".User", "UserName"),
                                     G_VARIANT_TYPE ("(v)"), NULL);
  if (answer == NULL)
    return NULL;
  g_autoptr (GVariant) value = NULL;
  g_variant_get (answer, "(v)", &value);
  return g_variant_is_of_type (value, G_VARIANT_TYPE_STRING) ? g_variant_dup_string (value, NULL) : NULL;
}

static gboolean
account (const SystemConfig *config, const SystemPerson *person, const char *method, GVariant *parameters,
         GError **error)
{
  g_autoptr (GVariant) given = g_variant_ref_sink (parameters);
  g_autoptr (GVariant) found = ask (config, ACCOUNTS, ACCOUNTS_PATH, ACCOUNTS, "FindUserById",
                                    g_variant_new ("(x)", (gint64) person->uid), G_VARIANT_TYPE ("(o)"), error);
  if (found == NULL)
    return FALSE;
  const char *path;
  g_variant_get (found, "(&o)", &path);
  /* Somebody who was deleted a moment ago may still be there, with the same
   * number: nothing meant for the one goes to the other. */
  g_autofree char *name = account_name (config, path);
  if (g_strcmp0 (name, person->name) != 0)
    {
      g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "AccountsService does not know %s yet", person->name);
      return FALSE;
    }
  g_autoptr (GVariant) answer = ask (config, ACCOUNTS, path, ACCOUNTS ".User", method, given, NULL, error);
  return answer != NULL;
}

static gboolean
delete_account (const SystemConfig *config, guint uid, gboolean files, GError **error)
{
  g_autoptr (GVariant) answer = ask (config, ACCOUNTS, ACCOUNTS_PATH, ACCOUNTS, "DeleteUser",
                                     g_variant_new ("(xb)", (gint64) uid, files), NULL, error);
  return answer != NULL;
}

/* AccountsService sees in /etc/passwd who is gone, half a second later. Until
 * then the next person, who gets the same number, would not be added well. */
static void
wait_until_forgotten (const SystemConfig *config, const SystemPerson *person)
{
  g_autofree char *path = g_strdup_printf (ACCOUNTS_PATH "/User%u", person->uid);
  for (int i = 0; i < 100; i++)
    {
      g_autofree char *name = account_name (config, path);
      if (g_strcmp0 (name, person->name) != 0)
        return;
      g_usleep (50 * 1000);
    }
  g_warning ("AccountsService still has %s", person->name);
}

/* Into the groups there are, or out of those they are in. */
static gboolean
set_groups (const SystemConfig *config, const char *name, const char *const *wanted, gboolean in, GError **error)
{
  g_autoptr (GHashTable) groups = read_groups (config, error);
  if (groups == NULL)
    return FALSE;
  for (const char *const *group = wanted; *group != NULL; group++)
    {
      if (!g_hash_table_contains (groups, *group) || member (groups, *group, name) == in)
        continue;
      const char *const argv[] = { config->gpasswd, in ? "-a" : "-d", name, *group, NULL };
      int status;
      g_autofree char *out = NULL;
      g_autofree char *errors = NULL;
      if (!system_run (argv, "gpasswd", config->environ, config->timeout, &status, &out, &errors, error))
        return FALSE;
      if (status != 0)
        {
          g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "cannot change the group %s: %s", *group,
                       g_strstrip (errors));
          return FALSE;
        }
    }
  return TRUE;
}

static gboolean
set_password (const SystemConfig *config, const SystemPerson *person, const char *password, GError **error)
{
  char salt[CRYPT_GENSALT_OUTPUT_SIZE];
  /* libcrypt's best, with the kernel's random bytes. */
  if (crypt_gensalt_rn (NULL, 0, NULL, 0, salt, sizeof salt) == NULL)
    return failed (error, "make a salt for the password");
  struct crypt_data *data = g_new0 (struct crypt_data, 1);
  const char *result = crypt_r (password, salt, data);
  g_autofree char *hash = result != NULL && result[0] == '$' ? g_strdup (result) : NULL;
  explicit_bzero (data, sizeof *data);
  g_free (data);
  if (hash == NULL)
    return failed (error, "hash the password");
  return account (config, person, "SetPassword", g_variant_new ("(ss)", hash, ""), error);
}

static gboolean
add (const SystemConfig *config, SystemPeopleChange *change, GError **error)
{
  g_autoptr (GVariant) answer = ask (config, ACCOUNTS, ACCOUNTS_PATH, ACCOUNTS, "CreateUser",
                                     g_variant_new ("(ssi)", change->login, change->name,
                                                    change->administrator ? 1 : 0),
                                     G_VARIANT_TYPE ("(o)"), error);
  if (answer == NULL)
    return FALSE;
  g_autoptr (GPtrArray) people = system_people_read (config, error);
  if (people == NULL)
    return FALSE;
  const SystemPerson *person = NULL;
  for (guint i = 0; i < people->len && person == NULL; i++)
    if (g_str_equal (((const SystemPerson *) people->pdata[i])->name, change->login))
      person = people->pdata[i];
  if (person == NULL)
    {
      g_set_error (error, SYSTEM_ERROR, SYSTEM_ERROR_FAILED, "%s was not added", change->login);
      return FALSE;
    }
  change->uid = person->uid;
  if (set_groups (config, person->name, DEVICES, TRUE, error)
      && (!change->administrator || set_groups (config, person->name, ADMINISTRATION, TRUE, error))
      && set_password (config, person, change->password, error))
    return TRUE;
  /* Half a person is none. */
  g_autoptr (GError) stays = NULL;
  if (!delete_account (config, person->uid, TRUE, &stays))
    g_warning ("cannot take %s back: %s", person->name, stays->message);
  else
    wait_until_forgotten (config, person);
  return FALSE;
}

/* Removes path, which may not be there. */
static gboolean
forget (const SystemConfig *config, const char *folder, const char *name, GError **error)
{
  g_autofree char *inside = g_build_filename (folder, name, NULL);
  g_autofree char *path = system_config_path (config, inside);
  return unlink (path) == 0 || errno == ENOENT || errno == ENOTDIR || failed (error, "forget a deleted person");
}

/* Raspberry Pi OS lets its first person use sudo without a password, with a
 * file that names them: it would be the next one's of that name. */
static gboolean
forget_sudo (const SystemConfig *config, const char *name, GError **error)
{
  g_autofree char *path = system_config_path (config, "/etc/sudoers.d/010_pi-nopasswd");
  g_autofree char *text = NULL;
  if (!g_file_get_contents (path, &text, NULL, NULL))
    return TRUE;
  gsize length = strlen (name);
  if (strncmp (text, name, length) != 0 || (text[length] != ' ' && text[length] != '\t'))
    return TRUE;
  return unlink (path) == 0 || failed (error, "take sudo away");
}

static gboolean
set_administrator (const SystemConfig *config, const SystemPerson *person, gboolean on, GError **error)
{
  if (person->administrator == on)
    return TRUE;
  return (on || forget_sudo (config, person->name, error))
         && set_groups (config, person->name, ADMINISTRATION, on, error)
         && account (config, person, "SetAccountType", g_variant_new ("(i)", on ? 1 : 0), error);
}

/* For root, and with it for administrators: the next person may get the
 * same number. kept says where, or "" when there is nothing. */
static gboolean
keep_home (const SystemConfig *config, GPtrArray *people, const SystemPerson *person, char **kept, GError **error)
{
  *kept = g_strdup ("");
  if (!g_str_has_prefix (person->home, "/home/") || strstr (person->home, "/..") != NULL)
    return TRUE;
  for (guint i = 0; i < people->len; i++)
    {
      const SystemPerson *other = people->pdata[i];
      if (other != person && g_str_equal (other->home, person->home))
        return TRUE;
    }
  g_autofree char *path = system_config_path (config, person->home);
  int folder = open (path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
  if (folder < 0)
    return errno == ENOENT || failed (error, "keep the files");
  gboolean done = (fchown (folder, geteuid (), getegid ()) == 0 && fchmod (folder, 0700) == 0)
                  || failed (error, "keep the files");
  close (folder);
  if (done)
    {
      g_free (*kept);
      *kept = g_strdup (person->home);
    }
  return done;
}

/* And the wrong ones before it, and what waits for them. */
static gboolean
forget_passcode (const SystemConfig *config, const SystemPerson *person, GError **error)
{
  SystemTries tries;
  system_tries_init (&tries, config->passcodes, config->passcode_memory);
  return system_passcode_remove (&tries, person->uid, error)
         && system_keys_unseal (&tries, person->name, person->uid, SYSTEM_TRIES_PASSCODE, error);
}

/* Without it nobody reads the passwords they saved, also in files that are
 * kept. */
static gboolean
forget_keys (const SystemConfig *config, const SystemPerson *person, GError **error)
{
  SystemTries tries;
  system_tries_init (&tries, config->passcodes, config->passcode_memory);
  return system_keys_delete (&tries, person->uid, error);
}

static gboolean
delete_person (const SystemConfig *config, GPtrArray *people, const SystemPerson *person,
               SystemPeopleChange *change, GError **error)
{
  /* What their number or their name would open to the next one. */
  g_autofree char *automatic = system_boot_read_autologin (config);
  if (g_str_equal (automatic, person->name) && !system_boot_set_autologin (config, "", error))
    return FALSE;
  if (!forget_sudo (config, person->name, error)
      || !forget (config, "/var/spool/cron/crontabs", person->name, error)
      || !forget (config, "/var/lib/systemd/linger", person->name, error)
      || !forget_passcode (config, person, error)
      || !delete_account (config, person->uid, !change->keep_files, error)
      /* Last: who could not be deleted still needs it. */
      || !forget_keys (config, person, error))
    return FALSE;
  wait_until_forgotten (config, person);
  if (change->keep_files)
    return keep_home (config, people, person, &change->kept, error);
  change->kept = g_strdup ("");
  return TRUE;
}

gboolean
system_people_make (const SystemConfig *config, guint caller, SystemPeopleChange *change, GError **error)
{
  /* Typing the password took a while. */
  if (!system_people_check (config, caller, change, error))
    return FALSE;
  if (change->kind == SYSTEM_PEOPLE_ADD)
    return add (config, change, error);
  g_autoptr (GPtrArray) people = system_people_read (config, error);
  const SystemPerson *person = people != NULL ? find (people, change->uid) : NULL;
  if (person == NULL)
    return people != NULL ? invalid (error, "there is no such person") : FALSE;
  switch (change->kind)
    {
    case SYSTEM_PEOPLE_SET_NAME:
      return account (config, person, "SetRealName", g_variant_new ("(s)", change->name), error);
    case SYSTEM_PEOPLE_SET_ADMINISTRATOR:
      return set_administrator (config, person, change->administrator, error);
    case SYSTEM_PEOPLE_SET_PASSWORD:
      return set_password (config, person, change->password, error)
             && forget_passcode (config, person, error);
    case SYSTEM_PEOPLE_DELETE:
      return delete_person (config, people, person, change, error);
    case SYSTEM_PEOPLE_ADD:
      break;
    }
  g_return_val_if_reached (FALSE);
}

void
system_people_change_free (SystemPeopleChange *change)
{
  if (change->password != NULL)
    explicit_bzero (change->password, strlen (change->password));
  g_free (change->password);
  g_free (change->login);
  g_free (change->name);
  g_free (change->kept);
  g_free (change);
}
