# mfruitos-hardware

The mFruit OS hardware service, `org.mfruitos.Hardware1` on the session bus:
the board, the USB serial devices, and a notification with the port when one
is plugged in. Its code is in [platform/hardware](../../platform/hardware/README.md),
its interfaces in [platform/dbus](../../platform/dbus/README.md) and what it
knows about boards in `hardware/`; `hardware/`, `dbus/` and `facts/` here are
links to them.

| Installs | What |
|---|---|
| `/usr/libexec/mfruitos-hardware` | The service, a C program on GLib and libgudev |
| `/usr/share/dbus-1/interfaces/org.mfruitos.Hardware1.Board.xml`, `org.mfruitos.Hardware1.Serial.xml` | Its interfaces, as compiled into it |
| `/usr/share/dbus-1/services/org.mfruitos.Hardware1.service` | D-Bus starts it when something calls it before the desktop has |
| `/usr/lib/systemd/user/mfruitos-hardware.service` | The systemd user unit, which `mfruitos-session.target` starts at login |
| `/usr/share/mfruitos/hardware/profiles/*/board.conf` | The boards: their names, pins and buses |
| `/usr/share/mfruitos/hardware/usb-serial.conf`, `board.svg` | Names for USB devices that say too little themselves, and the notification's picture |

After installing it, log out and in: the desktop session starts it at login.

It recommends `mfruitos-system`, which knows whether camera detection is on.

## Tests

- `tests/test_hardware.py`: builds it, runs the unit tests, then the service
  on a private session bus with USB devices made by umockdev.
- `tests/session/run.sh` (CI): installed on Raspberry Pi OS Lite.
- `tests/device/hardware.sh`: on a Pi, with a real device.
