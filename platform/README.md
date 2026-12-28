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
- [`dbus/`](dbus/README.md): the D-Bus interface files, the services'
  source of truth.
