/* The keyboard layout of the computer, for who has not chosen one and for the
 * login screen, in /etc/default/keyboard: mFruit OS's login screen and its
 * session read it, and so does the console. raspi-config changes the layout
 * there too, but knows no variants, and sets the console up again under a
 * desktop that runs. Here only the two lines of the layout change; the
 * console's own copy is made anew for the next start, with setupcon.
 *
 * A layout is written as in GNOME's settings: "au", or with its variant,
 * "us+dvorak". */
#pragma once

#include "config.h"

G_BEGIN_DECLS

/* The layout, the first when there are several; "us" when none is set, which
 * is what a keyboard then types. */
char *system_keyboard_read (const SystemConfig *config, GError **error);
/* Whether xkb-data's list of layouts has it. */
gboolean system_keyboard_valid (const SystemConfig *config, const char *layout);
gboolean system_keyboard_set (const SystemConfig *config, const char *layout, GError **error);

/* The file's text with this layout: its lines for the layout and the variant
 * changed, or added, and everything else as it was. */
char *system_keyboard_text (const char *text, const char *layout);

G_END_DECLS
