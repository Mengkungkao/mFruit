/* How a built-in panel (one on a DSI port, such as the Whisplay HAT Plus) is
 * turned, for what shows before anyone has logged in: the boot splash and the
 * login screen. Raspberry Pi OS has no setting for it, and the kernel takes it
 * on the line of cmdline.txt:
 *
 *   video=DSI-1:panel_orientation=right_side_up
 *
 * The kernel tells the boot splash, and mFruit OS's login screen reads the
 * line itself. Only this option is ever added, changed or taken away; the
 * line as it was before the first change stays in cmdline.txt.before-rotation.
 *
 * The degrees are those of Settings' Display page and of wl_output, counted
 * the way wlroots and the boot splash do. */
#pragma once

#include "config.h"

G_BEGIN_DECLS

/* Whether text is "0", "90", "180" or "270". */
gboolean system_panel_rotation_valid (const char *text);
/* Those degrees; "0" when the line says nothing of it. */
char *system_panel_read_rotation (const SystemConfig *config, GError **error);
gboolean system_panel_set_rotation (const SystemConfig *config, const char *rotation, GError **error);

/* The line with the option for this panel ("DSI-1") in place of any other
 * panel_orientation option for a DSI port; without one for "0". */
char *system_panel_line (const char *line, const char *panel, const char *rotation);

G_END_DECLS
