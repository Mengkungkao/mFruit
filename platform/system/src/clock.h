/* The computer's clock, through systemd-timedated
 * (org.freedesktop.timedate1), as timedatectl does: whether it sets itself
 * from the network, with the time service that is installed
 * (systemd-timesyncd on Raspberry Pi OS), and setting it by hand.
 *
 * mfruitos-system runs as root, which systemd-timedated asks nothing more
 * of: polkit has decided before. */
#pragma once

#include "config.h"

G_BEGIN_DECLS

#define SYSTEM_TIMEDATED "org.freedesktop.timedate1"
#define SYSTEM_TIMEDATED_PATH "/org/freedesktop/timedate1"

/* Whether the clock sets itself from the network. Fails when no service that
 * could is installed. Blocks, for a worker thread, as the next does. */
gboolean system_clock_read_network (const SystemConfig *config, gboolean *on, GError **error);
/* Turns it on or off, now and when the computer starts. systemd-timedated
 * answers once the time service has started or stopped. */
gboolean system_clock_set_network (const SystemConfig *config, gboolean on, GError **error);

/* Whether the clock can be set to this time, in microseconds since 1970 in
 * UTC: from 2000 to 2099. */
gboolean system_clock_time_valid (gint64 usec);

/* What an answer of systemd-timedated's means, as SYSTEM_ERROR_FAILED. */
GError *system_clock_refused (const GError *error);

G_END_DECLS
