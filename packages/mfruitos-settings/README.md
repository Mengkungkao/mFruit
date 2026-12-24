# mfruitos-settings

The mFruit OS Settings app. Its code is in
[desktop/settings](../../desktop/settings/README.md); `settings/` here is a
link to it, and `MFruit/` a link to the MFruit module, which the build's
`qmllint` and QML tests need (the package does not install it:
`mfruitos-theme` does).

| Installs | What |
|---|---|
| `/usr/bin/mfruit-settings` | The app, a C++ program with its QML views (the module `MFruit.Settings`) and its pages (`pages.json`) built in |
| `/usr/share/applications/org.mfruitos.Settings.desktop` | Its desktop file: the shell's home screen and search show it as Settings |
| `/usr/share/icons/hicolor/scalable/apps/org.mfruitos.Settings.svg` | Its icon, drawn for mFruit OS |
| `/usr/share/man/man1/mfruit-settings.1.gz` | Its manual page |

The build is CMake's (`debian/rules`), so the package is
`Architecture: any`, and it runs the tests: the catalog, search and the
navigator in C++, the command line, `qmllint` on every QML file with no
warning allowed, and the window driven with the keyboard, the mouse and a
finger, off screen. It depends on `mfruitos-theme` 0.9, for the glyphs of
its pages, and the Qt Quick modules and Wayland platform it uses.

## Tests

- The build's tests, above (`ctest`).
- `tests/test_settings.py`: the files the build installs and lints, the
  pages and their glyphs, the desktop file.
- `tests/session/run.sh` (CI): installed on Raspberry Pi OS Lite and run in
  the mFruit OS session in labwc, where keys typed with `wtype` search,
  open a page and go back (`tests/test_session_dpkg.py`).
- `tests/device/settings.sh`: on a Pi, with you at the screen.
