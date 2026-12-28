# Board detection: what the computer is, and what is plugged into it

The owner approved this design on 2026-12-29, for task 1 of the hardware
prompt (board detection; GPIO & Sensors, Development Studio and Camera are
later tasks and will read what this gives them).

## Why

Someone who plugs in an ESP32 needs the name of its port before they can do
anything with it, and finding it takes a terminal. The desktop knows it the
moment the board is plugged in, so it says so.

Done when: plugging in an ESP32 shows a desktop notification naming the port.

## What it does

- A USB serial device plugged in while someone is logged in shows a
  notification:

  ```
  ESP32 board connected
  Port: /dev/ttyACM0
  ```

- Over D-Bus, for the apps to come: the board's name, its memory, the pins of
  its 40-pin header, which of I2C, SPI, the serial port and camera detection
  are on, and the USB serial devices, as they come and go.

What is there already when the session starts is not announced. Nor is a
device that comes back within three seconds on the same port: an ESP32 with its
own USB leaves and returns when it restarts. Longer, and someone who pulls the
plug and puts it back would see nothing. A device plugged in later takes the place of its old notification.

A board with two serial ports gets one notification with both. If the person
may not use the port, the notification names the group they are not in.

## Names

Most ESP32 boards have a USB chip between the ESP32 and the plug, and only
that chip tells the computer its name, so those show as `CP210x UART Bridge
connected`. The ESP32-C3 the owner has, and others with USB of their own,
say `303a:1001`, which `hardware/usb-serial.conf` names `ESP32 board`. The name
is the first of: that file, udev's hardware database, what the device calls
itself, `USB serial device`.

## Approaches

| | For | Against |
|---|---|---|
| **A service of its own in the session** (chosen) | Runs as the person, without rights; hears every plug; new files only, so it meets no unmerged work | One more process, asleep nearly always |
| In `mfruitos-core` | No new process | D-Bus starts it when it is first called, so it would miss a plug before that |
| In `mfruitos-system` | Knows the Pi's interfaces already | Runs as root, which this does not need, and cannot reach the person's notifications |
| In the shell | Always there, and draws the notifications | Apps would need the shell to know about hardware; two branches are changing it now |

## How

`mfruitos-hardware`, a C program on GLib and libgudev (`platform/hardware/`),
serves `org.mfruitos.Hardware1` on the session bus. `mfruitos-session.target`
starts it with the desktop; D-Bus starts it if something calls it before.

- **Board.** The model is `/proc/device-tree/model`. The profile is the folder
  in `hardware/profiles/` whose `board.conf` has one of the board's
  `/proc/device-tree/compatible` names. It has the header's pins and the
  device nodes of the header's buses. A board without a profile still has a
  model, memory and USB devices, and no pins or buses.
- **Memory** is rounded up to the size that is sold, as in Settings' About.
- **Interfaces.** I2C, SPI and serial are on when the kernel has the profile's
  nodes, which is what an app can use now, before or after a restart. Camera
  detection has no node, so that is `mfruitos-system`'s setting.
- **USB devices.** udev's events for `tty` devices with `ID_BUS=usb`. No port
  name is written in the code.

The code knows no board: facts about boards are in `hardware/`.

## Left out

- Which ESP32 or Arduino it is, and anything to do with the port: Development
  Studio (task 3).
- Setting pins and scanning I2C: GPIO & Sensors (task 2).
- Adding the first user to `dialout`: Raspberry Pi OS's first-boot setup does
  it (`/etc/cloud/cloud.cfg`), so there is a check in the device test and no
  code.
- A profile for the Raspberry Pi 5, which cannot be tested yet.

## Tests

- Unit tests in C: the profile files, choosing one, memory, names.
- The service on a private bus, with USB devices made by umockdev and a
  stand-in for the shell's notifications.
- In the session test's container: installed, and it answers.
- On the Pi 4B with the owner's ESP32-C3.
