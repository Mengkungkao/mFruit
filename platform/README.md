# platform

System services the desktop and apps use, over D-Bus with polkit.

- [`pi/`](pi/README.md): `raspi.py`, Raspberry Pi settings (I2C, SPI, serial
  port, camera, SSH, VNC, Wi-Fi country, hostname, boot mode) through
  `raspi-config nonint`.
- [`core/`](core/README.md): `mfruitos-core`, `org.mfruitos.Core1` on the
  session bus: the installed apps, starting them, which run, and the
  person's settings. C on GLib.
- [`system/`](system/README.md): `mfruitos-system`, `org.mfruitos.System1`
  on the system bus: hostname, time zone, the clock (through
  systemd-timedated), Raspberry Pi interfaces (through
  `raspi-config nonint`), restart and shut down, each behind polkit. C on
  GLib. Beside it, `mfruitos-wifi-keepalive` keeps a quiet computer's Wi-Fi
  connection.
- [`hardware/`](hardware/README.md): `mfruitos-hardware`,
  `org.mfruitos.Hardware1` on the session bus: the board and its pins, the
  USB serial devices, and a notification when one is plugged in. C on GLib
  and libgudev.
- [`sdk/`](sdk/README.md): the template and the sample for who makes an app.
- [`apps/`](apps/README.md): `mfruit-app`, which installs, updates, rolls back,
  removes and starts apps in mFruit OS's own format. C on GLib, json-glib and
  libarchive.
- [`api/`](api/README.md): the schema of such an app's `manifest.json`.
- [`dbus/`](dbus/README.md): the D-Bus interface files, the services'
  source of truth.
