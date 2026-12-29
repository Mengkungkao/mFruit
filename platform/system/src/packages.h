/* The packages apt has downloaded, kept in /var/cache/apt/archives after
 * they are installed. */
#pragma once

#include "config.h"

G_BEGIN_DECLS

/* Deletes them with `apt-get clean`. Fails with SYSTEM_ERROR_FAILED and
 * apt's own words, such as while something is being installed: apt does not
 * wait for that here. Blocks until apt-get ends: for a worker thread. */
gboolean system_packages_clear (const SystemConfig *config, GError **error);

G_END_DECLS
