# platform/hardware: mfruitos-hardware

`mfruitos-hardware` serves `org.mfruitos.Hardware1` on the D-Bus session bus:
the board mFruit OS runs on, and the USB devices with a serial port, such as an
ESP32 or an Arduino. When one is plugged in, it shows a notification with its
port. The desktop session starts it, and it runs as the person logged in.

| | |
|---|---|
| Bus | the session bus |
| Name | `org.mfruitos.Hardware1` |
| Object | `/org/mfruitos/Hardware1` |
| Interfaces | [`org.mfruitos.Hardware1.Board`](../dbus/org.mfruitos.Hardware1.Board.xml), [`org.mfruitos.Hardware1.Serial`](../dbus/org.mfruitos.Hardware1.Serial.xml) |
| Started by | the desktop session (`mfruitos-hardware.service`), or D-Bus on a call before that |

The interface files in [`platform/dbus/`](../dbus/README.md) are the
interface, as in [`platform/core`](../core/README.md): compiled in, and the
service does not start if its handlers are not exactly theirs.

## From a terminal

```sh
# The board, its pins, and which interfaces are on
busctl --user get-property org.mfruitos.Hardware1 /org/mfruitos/Hardware1 org.mfruitos.Hardware1.Board Model Profile Memory
busctl --user --json=pretty call org.mfruitos.Hardware1 /org/mfruitos/Hardware1 org.mfruitos.Hardware1.Board GetHeader
busctl --user --json=pretty call org.mfruitos.Hardware1 /org/mfruitos/Hardware1 org.mfruitos.Hardware1.Board GetInterfaces

# The USB serial devices, and what happens as one is plugged in
busctl --user --json=pretty get-property org.mfruitos.Hardware1 /org/mfruitos/Hardware1 org.mfruitos.Hardware1.Serial Devices
busctl --user monitor org.mfruitos.Hardware1

# What it does: its log
journalctl --user-unit mfruitos-hardware
```

## The board

The model is `/proc/device-tree/model`, as the firmware gives it. Everything
else about a board is in its folder in `hardware/profiles/`, in `board.conf`:
the board's names in `/proc/device-tree/compatible`, the pins of its header,
and the device nodes of the header's buses. To add a board, add a folder; the
code knows none by name.

I2C, SPI and the serial port are on when the kernel has their nodes, which is
what an app can use now. Camera detection has no node, so `GetInterfaces` asks
`mfruitos-system` for the setting, and leaves it out when there is no answer.

## USB serial devices

udev says when a `tty` device comes and goes; those with `ID_BUS=usb` count. A
device's name is the first of these that there is:

1. `hardware/usb-serial.conf`, for devices that say too little themselves,
2. udev's hardware database,
3. what the device calls itself,
4. "USB serial device".

Many boards have a USB chip between their processor and the plug, and only that
chip has a name: an ESP32 with a CP2102 shows as "CP210x UART Bridge".

The notification comes 0.4 seconds after the plug, so that a device with two
ports gets one with both. It does not come

- for what is there when the session starts,
- when a device is back within three seconds with the same ports: an ESP32
  with its own USB leaves and returns when it restarts.

A device that is plugged in again later replaces its old notification.

## Code

| File | What |
|---|---|
| `src/main.c` | The program (`/usr/libexec/mfruitos-hardware`): options, the log, the bus name |
| `src/board.c` | The board: `/proc` and the profiles |
| `src/serial.c` | The USB serial devices, from udev |
| `src/announce.c` | The notifications, and when there is none |
| `src/service.c` | D-Bus: the interfaces compiled in, the handlers, the signals |
| `tests/test-*.c` | Unit tests (GLib's test framework), run by `ctest` |

Build it and run its unit tests with CMake (it needs `libglib2.0-dev` and
`libgudev-1.0-dev`):

```sh
cmake -S platform/hardware -B build/hardware && cmake --build build/hardware && ctest --test-dir build/hardware
```

`--debug` or `MFRUITOS_HARDWARE_DEBUG=1` logs more. For tests,
`MFRUITOS_HARDWARE_ROOT` is put before every path it reads in `/proc` and
`/dev` but the USB ports', `MFRUITOS_HARDWARE_DATA` is the folder used in
place of `/usr/share/mfruitos/hardware`, and `MFRUITOS_HARDWARE_RETURN_MS`
replaces the three seconds.

## Limits

- An ESP32 with its own USB that sleeps for more than three seconds at a time
  is announced each time it wakes, as its USB is off while it sleeps.
- It cannot say which ESP32 it is: they all have the same USB ID.
- The memory is that of the whole computer as sold, not what is free.
