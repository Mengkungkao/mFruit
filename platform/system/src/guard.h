/* What the computer's own log says about somebody who may not belong here:
 * many wrong passwords in a short time, and a login over the network from a
 * device that has never logged in before. It reads entries that sshd, sudo
 * and the login screen wrote; the caller says which program wrote each, as
 * journald saw it, so that no other program's words count.
 *
 * It is a sign, not proof, and much can happen without one. */
#pragma once

#include <glib.h>

G_BEGIN_DECLS

/* This many wrong passwords within this many seconds. */
#define GUARD_TRIES 5
#define GUARD_SECONDS 600

typedef enum {
  GUARD_PASSWORDS,  /* many wrong passwords */
  GUARD_NEW_DEVICE, /* a login over the network from a device never seen */
} GuardKind;

typedef struct {
  guint64 id;
  GuardKind kind;
  gint64 when; /* seconds since 1970 */
  char *who;   /* the person's name here, or "" */
  char *from;  /* the address, or "" when it was at the computer itself */
} GuardWarning;

typedef struct _Guard Guard;

/* The hardware address behind an address on the same network, or NULL. To be
 * freed. */
typedef char *(*GuardNeighbour) (const char *address, gpointer data);

/* The devices that have logged in are kept in the file `known`. */
Guard *guard_new (const char *known, GuardNeighbour neighbour, gpointer data);
void guard_free (Guard *guard);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (Guard, guard_free)

/* No device is known: the first time it runs on this computer. */
gboolean guard_is_new (Guard *guard);
/* Keeps the file, with nobody in it if need be. */
void guard_keep (Guard *guard);

/* The programs whose words count, ended by NULL. */
const char *const *guard_programs (void);

/* One entry of the log. With learning, a device that logged in is only
 * remembered. TRUE if there is a new warning. */
gboolean guard_entry (Guard *guard, const char *program, const char *message, gint64 when, gboolean learning);

/* The warnings nobody has put away yet, as GuardWarning, oldest first. */
GPtrArray *guard_warnings (Guard *guard);
/* Puts one away; FALSE if there is none of that number. */
gboolean guard_dismiss (Guard *guard, guint64 id);

/* The hardware address for an address in a file like /proc/net/arp. */
char *guard_arp (const char *file, const char *address);

G_END_DECLS
