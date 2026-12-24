/* The time zone: which one the computer is in, whether a name is one, and
 * the ones to choose from. raspi-config has no get_ function for it, so it
 * is read from where raspi-config and tzdata put it: the link
 * /etc/localtime, else /etc/timezone. */
#pragma once

#include "config.h"

G_BEGIN_DECLS

/* The time zone, such as "Europe/London": where /etc/localtime links to
 * in the zoneinfo folder, else the first line of /etc/timezone, else
 * "Etc/UTC", as with no /etc/localtime the clock is in UTC. */
char *system_timezone_read (const SystemConfig *config);

/* Whether name is a time zone of the tz database: letters, digits, '_',
 * '-' and '+' in parts separated by '/', not in posix/ or right/, and a
 * time zone file (TZif) in the zoneinfo folder. */
gboolean system_timezone_valid (const SystemConfig *config, const char *name);

/* The zones of zone1970.tab and Etc/UTC, sorted. */
GStrv system_timezones (const SystemConfig *config, GError **error);

G_END_DECLS
