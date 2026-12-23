# mfruitos-core

The mFruit OS core service, `org.mfruitos.Core1` on the session bus: the
installed apps, starting them, which run, and the person's settings. Its code
is in [platform/core](../../platform/core/README.md) and its interfaces in
[platform/dbus](../../platform/dbus/README.md); `core/` and `dbus/` here are
links to them.

| Installs | What |
|---|---|
| `/usr/libexec/mfruitos-core` | The service, a C program on GLib |
| `/usr/share/dbus-1/interfaces/org.mfruitos.Core1.Apps.xml`, `org.mfruitos.Core1.Settings.xml` | Its interfaces, as compiled into it |
| `/usr/share/dbus-1/services/org.mfruitos.Core1.service` | D-Bus starts it on the first call |
| `/usr/lib/systemd/user/mfruitos-core.service` | ... through this systemd user unit |

It builds with CMake against GLib (`libglib2.0-dev`), and the build runs its
unit tests. It depends on GLib and a session bus (`dbus-user-session` on
mFruit OS). It starts apps as systemd services when a systemd user manager
runs, as in every mFruit OS login.

## Tests

- `tests/test_core.py`: builds it, runs the unit tests, then the service on
  a private session bus, with and without a stand-in systemd.
- `tests/session/run.sh` (CI): installed on Raspberry Pi OS Lite, called with
  `busctl --user` in the desktop session.
- `tests/device/core.sh`: on a Pi.
