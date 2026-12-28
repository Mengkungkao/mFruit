# mfruitos-store

mFruit Store. Its code is in
[applications/mfruit-store](../../applications/mfruit-store/README.md); `mfruit-store/` here is a
link to it, `common/` a link to what it shares with Settings and the shell,
and `MFruit/` a link to the MFruit module, which the build's `qmllint` and QML
tests need (the package does not install it: `mfruitos-theme` does).

| Installs | What |
|---|---|
| `/usr/bin/mfruit-store` | The app, a C++ program with its QML views (the module `MFruit.Store`) built in |
| `/usr/share/applications/org.mfruitos.Store.desktop` | Its desktop file: the shell's home screen and search show it as Store |
| `/usr/share/icons/hicolor/scalable/apps/org.mfruitos.Store.svg` | Its icon, drawn for mFruit OS |
| `/usr/share/man/man1/mfruit-store.1.gz` | Its manual page |

It depends on:

- `packagekit`, which installs, updates and removes, as root, with apt;
- `mfruitos-system` 0.6, whose polkit rule lets an administrator at the
  screen do that without a password;
- `appstream`, with which apt gets the catalogue of apps with its lists, and
  `apt-config-icons`, their icons;
- `mfruitos-core`, which starts an app from its page;
- `mfruitos-theme` 0.12, the Qt Quick modules and Wayland platform it uses,
  and `qt6-svg-plugins` for apps' drawn icons.

It runs nothing as root, and has no service. `mfruitos-desktop` does not bring
it yet.

The build is CMake's (`debian/rules`), so the package is `Architecture: any`,
and it runs the tests: the catalogue and the list with its search, installing
and removing against a stand-in for PackageKit on a private bus, the program
itself, `qmllint` on every QML file with no warning allowed, and the window
driven with the keyboard and the mouse, off screen (so the build needs
`dbus-daemon`, unless `nocheck`).

## Tests

- The build's tests, above (`ctest`).
- `tests/test_mfruit_store.py`: the files the build installs and lints, the desktop
  file, what the package needs.
- `tests/session/run.sh` (CI): installed on Raspberry Pi OS Lite and run in
  the mFruit OS session in labwc, where it installs and removes VLC with the
  real PackageKit and apt, and waits while something else has apt's lock
  (`tests/test_session_dpkg.py`).
- `tests/device/mfruit-store.sh`: on a Pi, with you at the screen.
