/* The notification for a USB serial device that was plugged in: one for each
 * device, with its ports. */
#pragma once

#include <gio/gio.h>

#include "serial.h"

G_BEGIN_DECLS

typedef struct HardwareAnnouncer HardwareAnnouncer;

/* Sends to org.freedesktop.Notifications on bus, with the picture icon.
 * A device that comes back within return_ms, with the same ports, is not
 * announced again. */
HardwareAnnouncer *hardware_announcer_new (GDBusConnection *bus, const char *icon, guint return_ms);
void hardware_announcer_free (HardwareAnnouncer *announcer);

/* A port that is there when the service starts: not announced, now or when
 * its device comes back at once. */
void hardware_announcer_there (HardwareAnnouncer *announcer, const HardwarePort *port);
void hardware_announcer_plugged (HardwareAnnouncer *announcer, const HardwarePort *port);
void hardware_announcer_unplugged (HardwareAnnouncer *announcer, const HardwarePort *port);

G_END_DECLS
