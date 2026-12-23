// Lifts rfkill's soft block on one kind of radio, as `rfkill unblock
// bluetooth` does, by writing an event to /dev/rfkill. systemd-logind gives
// the person logged in on the screen access to /dev/rfkill, so this needs no
// privileges. BlueZ cannot turn on an adapter that rfkill blocks.
#pragma once

#include <QString>

namespace rfkill {

// Linux's rfkill types (linux/rfkill.h).
enum Type : quint8 {
    Wlan = 1,
    Bluetooth = 2,
};

// The device written to: MFRUIT_RFKILL_DEVICE if it is set (for tests),
// otherwise /dev/rfkill.
QString devicePath();

// Unblocks every radio of the type. Returns what went wrong, or an empty
// string. A hardware switch still blocks the radio.
QString unblock(Type type);

} // namespace rfkill
