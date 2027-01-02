/* How the computer starts: to the desktop or to a text console, which is
 * systemd's default target, and who is logged in automatically.
 *
 * raspi-config's boot options know no desktop but LightDM's, which mFruit OS
 * does not use: do_boot_target B2 fails without it. So the target is asked
 * of systemd itself, as `systemctl set-default` does. Automatic login is
 * raspi-config's do_autologin, which writes a drop-in for getty@tty1.service;
 * mFruit OS's login screen (mfruitos-greeter) reads the same file, so one
 * choice covers the console and the desktop.
 *
 * All of these block: the service calls them in a worker thread. */
#pragma once

#include "config.h"

#include <pwd.h>

G_BEGIN_DECLS

#define SYSTEM_SYSTEMD "org.freedesktop.systemd1"

/* What the computer starts to with target as its default: "desktop",
 * "console", or NULL for another target. */
const char *system_boot_of_target (const char *target);
/* "desktop" or "console", or NULL with SYSTEM_ERROR_FAILED. */
const char *system_boot_read_to (const SystemConfig *config, GError **error);
gboolean system_boot_set_to (const SystemConfig *config, const char *to, GError **error);

/* Whether this line of /etc/passwd is a person who can log in. */
gboolean system_boot_logs_in (const struct passwd *person);
/* Whether name is a person who can log in: in /etc/passwd, with a user ID
 * from 1000 to 60000 and a shell, as the login screen lists them. */
gboolean system_boot_person (const SystemConfig *config, const char *name);
/* The person logged in automatically, or "". */
char *system_boot_read_autologin (const SystemConfig *config);
/* user: a name that system_boot_person takes, or "" for nobody. */
gboolean system_boot_set_autologin (const SystemConfig *config, const char *user, GError **error);

G_END_DECLS
