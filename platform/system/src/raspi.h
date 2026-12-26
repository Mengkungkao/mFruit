/* Running Raspberry Pi's raspi-config: `raspi-config nonint <function>
 * <values>`, its non-interactive interface. A get_* function prints 0 when
 * a setting is on and 1 when it is off; a do_* function takes 0 to turn a
 * setting on and 1 to turn it off.
 *
 * These block until raspi-config ends: the service calls them in a worker
 * thread. */
#pragma once

#include "config.h"

G_BEGIN_DECLS

/* Runs `raspi-config nonint args...`, with no input, as for caller (which
 * may be NULL: raspi-config then picks the person itself). Its standard
 * output goes to out, which may be NULL. With status NULL, an exit status
 * other than 0 is an error; otherwise it goes to status. Fails with
 * SYSTEM_ERROR_FAILED when raspi-config is missing, does not finish within
 * the configured time (it and what it started are then killed) or, with
 * status NULL, fails. */
gboolean system_raspi_run (const SystemConfig *config, const SystemCaller *caller, const char * const *args,
                           int *status, char **out, GError **error);

/* A get_* function's answer: on (0) or off (1). */
gboolean system_raspi_flag (const SystemConfig *config, const char *function, gboolean *on, GError **error);

/* Installs package with `apt-get install`, as raspi-config itself does for a
 * VNC server. */
gboolean system_raspi_install (const SystemConfig *config, const char *package, GError **error);

/* Runs argv, whose name in messages is call, with no input, in environ:
 * its exit status, what it printed and its errors. Fails with
 * SYSTEM_ERROR_FAILED when it cannot be run or does not end within timeout
 * seconds (it and what it started are then killed). */
gboolean system_run (const char * const *argv, const char *call, char **environ, guint timeout, int *status,
                     char **out, char **errors, GError **error);

/* "raspi-config nonint <args> failed with exit status <status>: <detail>". */
char *system_raspi_failure (const char * const *args, int status, const char *detail);

G_END_DECLS
