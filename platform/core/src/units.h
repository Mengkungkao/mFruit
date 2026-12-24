/* systemd unit names for apps.
 *
 * systemd's convention for desktops (https://systemd.io/DESKTOP_ENVIRONMENTS/)
 * names the unit an app runs in after the app:
 *
 *     app[-<launcher>]-<ID>[@<random>].service
 *     app[-<launcher>]-<ID>[-<random>].scope
 *
 * where <ID> is the desktop file ID without ".desktop", escaped as
 * systemd-escape does, so that it has no '-' of its own. mfruitos-core's
 * launcher name is "mfruit", the shell's too: the shell starts apps in
 * app-mfruit-<ID>-<random>.scope, mfruitos-core in
 * app-mfruit-<ID>@<random>.service.
 */
#pragma once

#include <glib.h>

G_BEGIN_DECLS

#define CORE_LAUNCHER "mfruit"

/* As systemd-escape does: a byte that is not a letter, a digit, ':', '_'
 * or a '.' that does not lead becomes \xNN. */
char *core_unit_escape (const char *text);
/* \xNN back to bytes; a result that is not UTF-8 is made so. */
char *core_unit_unescape (const char *text);
/* The unit mfruitos-core starts an app in. */
char *core_service_name (const char *app_id, const char *random);
/* The desktop file IDs a unit can be named after, the likeliest first;
 * empty if it is no app's unit. */
GStrv core_unit_candidates (const char *unit);
/* The desktop file ID, in known (a set of strings), of the app a unit is
 * named after, or NULL. */
const char *core_app_of_unit (const char *unit, GHashTable *known);
/* The unit name in a systemd object path such as
 * /org/freedesktop/systemd1/unit/app_2dfoo_2eservice. */
char *core_unit_of_path (const char *path);

G_END_DECLS
