# mfruitos-processing

Processing, which shows what is running. Its code is in
[applications/mfruit-processing](../../applications/mfruit-processing/README.md);
`mfruit-processing/` here is a link to it, `common/` a link to what it shares
with Settings, mFruit Store and the shell, and `MFruit/` a link to the MFruit
module, which the build's `qmllint` and QML tests need (the package does not
install it: `mfruitos-theme` does).

| Installs | What |
|---|---|
| `/usr/bin/mfruit-processing` | The app, a C++ program with its QML views (the module `MFruit.Processing`) built in |
| `/usr/share/applications/org.mfruitos.Processing.desktop` | Its desktop file: the home screen and search show it as Processing |
| `/usr/share/icons/hicolor/scalable/apps/org.mfruitos.Processing.svg` | Its icon, drawn for mFruit OS |
| `/usr/share/man/man1/mfruit-processing.1.gz` | Its manual page |

It depends on:

- `mfruitos-core`, which knows the names and the icons of the apps;
- `mfruitos-theme` 0.13, the Qt Quick modules and the Wayland platform it
  uses, and `qt6-svg-plugins` for apps' drawn icons.

It runs nothing as root, has no service and no polkit action.
`mfruitos-desktop` 0.12 brings it, and hides htop's own entry.

The build is CMake's (`debian/rules`), so the package is `Architecture: any`,
and it runs the tests: reading a made-up `/proc`, adding up, the list, the
figures, and quitting against stand-ins for systemd, `mfruitos-core` and the
compositor on private buses; `qmllint` on every QML file with no warning
allowed; and the window driven with the keyboard and the mouse, off screen (so
the build needs `dbus-daemon`, unless `nocheck`).

## Tests

- The build's tests, above (`ctest`).
- `tests/test_mfruit_processing.py`: the files the build installs and lints,
  the desktop file, what the package needs.
- `tests/session/run.sh` (CI): installed on Raspberry Pi OS Lite and run in
  the mFruit OS session in labwc, where it lists, quits and force quits a
  real app (`tests/test_session_dpkg.py`).
- `tests/device/processing.sh`: on a Pi, with you at the screen.
