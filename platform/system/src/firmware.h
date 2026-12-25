/* What the Raspberry Pi's firmware says about its power supply and its heat:
 * `vcgencmd get_throttled`, Raspberry Pi's own tool. The kernel's files say
 * only part of it: after Linux 6.6 just an alarm for the voltage. */
#pragma once

#include "config.h"

G_BEGIN_DECLS

/* The seconds vcgencmd may take: it answers at once, or hangs. */
#define SYSTEM_FIRMWARE_TIMEOUT 10

/* The firmware's flags, as org.mfruitos.System1.Power.GetThrottled gives
 * them. Fails with SYSTEM_ERROR_FAILED when vcgencmd is missing, fails (as
 * on a computer that is not a Raspberry Pi) or says something else. Blocks
 * until vcgencmd ends: for a worker thread. */
gboolean system_firmware_throttled (const SystemConfig *config, guint32 *flags, GError **error);

G_END_DECLS
