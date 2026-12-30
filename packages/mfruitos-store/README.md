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
| `/usr/share/mfruit-store/discover.json` | The apps that Discover shows |
| `/usr/share/man/man1/mfruit-store.1.gz` | Its manual page |

A second package, `mfruitos-store-pi-apps`, is the plugin for the apps of
Pi-Apps: a script and the window that asks for the password, in
`/usr/libexec/mfruitos-store-pi-apps`, and the list of apps that are not shown,
in `/usr/share/mfruitos-store-pi-apps`. It depends on
what Pi-Apps' scripts use. Removing it leaves the apps installed with it, and
each person's copy of Pi-Apps in `~/.local/share/mfruit-store`.

It depends on:

- `packagekit`, which installs, updates and removes, as root, with apt;
- `mfruitos-system` 0.6, whose polkit rule lets an administrator at the
  screen do that without a password;
- `appstream`, with which apt gets the catalogue of apps with its lists, and
  `apt-config-icons`, their icons;
- `mfruitos-core`, which starts an app from its page;
- `mfruitos-theme` 0.13, the Qt Quick modules and Wayland platform it uses,
  and `qt6-svg-plugins` for apps' drawn icons.

It runs nothing as root itself, and has no service (what the plugin's scripts
do is another matter: see the app's README). `mfruitos-desktop` does not bring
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
- `tests/test_store_pi_apps.py`: the plugin's script, with a small Pi-Apps and
  a stand-in for `sudo`.
- `tests/session/run.sh` (CI): installed on Raspberry Pi OS Lite and run in
  the mFruit OS session in labwc, where it installs and removes VLC with the
  real PackageKit and apt, and waits while something else has apt's lock
  (`tests/test_session_dpkg.py`).
- `tests/device/mfruit-store.sh`: on a Pi, with you at the screen.
