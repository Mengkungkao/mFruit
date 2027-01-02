/* The people who can log in: adding, changing and deleting them, with
 * AccountsService (org.freedesktop.Accounts), and with what it leaves out:
 * who may not be deleted, the groups for what is connected to the computer,
 * and what a deleted person would leave to the next one with their number.
 *
 * These block: the service calls them in a worker thread. */
#pragma once

#include "config.h"

G_BEGIN_DECLS

typedef struct {
  guint uid;
  char *name;       /* the login name */
  char *real_name;  /* the one that is seen, or "" */
  char *home;
  gboolean administrator;
} SystemPerson;

/* Everybody the login screen lists, by number, as SystemPerson. */
GPtrArray *system_people_read (const SystemConfig *config, GError **error);
/* The same as List's a(ussbb). */
GVariant *system_people_list (const SystemConfig *config, GError **error);

gboolean system_people_login_valid (const char *login);
gboolean system_people_name_valid (const char *name);
gboolean system_people_password_valid (const char *password);

typedef enum {
  SYSTEM_PEOPLE_ADD,
  SYSTEM_PEOPLE_SET_NAME,
  SYSTEM_PEOPLE_SET_ADMINISTRATOR,
  SYSTEM_PEOPLE_SET_PASSWORD,
  SYSTEM_PEOPLE_DELETE,
} SystemPeopleKind;

typedef struct {
  SystemPeopleKind kind;
  guint uid;               /* whom; ADD sets it */
  char *login;
  char *name;
  char *password;
  gboolean administrator;
  gboolean keep_files;
  char *kept;              /* DELETE sets it: where the files are, or "" */
} SystemPeopleChange;

void system_people_change_free (SystemPeopleChange *change);

/* Whether caller's change can be made: SYSTEM_ERROR_INVALID says why not. */
gboolean system_people_check (const SystemConfig *config, guint caller, const SystemPeopleChange *change,
                              GError **error);
/* Makes it, after checking again. */
gboolean system_people_make (const SystemConfig *config, guint caller, SystemPeopleChange *change, GError **error);

G_END_DECLS
