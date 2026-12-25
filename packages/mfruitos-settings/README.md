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
finger, off screen, the Wi-Fi and Bluetooth pages against python-dbusmock's
NetworkManager and stand-ins for `mfruitos-system` and BlueZ on a private bus,
the Sound page against a PulseAudio of the tests' own, and the Display page
against a Wayland compositor of the tests' own and the real `kanshi` (so the
build needs `dbus-daemon`, `python3-dbusmock`, `pulseaudio`,
`pulseaudio-utils` and `kanshi`, unless `nocheck`). It
depends on `mfruitos-theme` 0.10, for the glyphs of its pages and the
sheets' greyed-out Done, on `tzdata` for the list of Wi-Fi countries, and
on the Qt Quick modules and Wayland platform it uses. It recommends
`network-manager`, which the Wi-Fi page drives, and `mfruitos-system`, which
sets the Wi-Fi country, `bluez`, which the Bluetooth page drives, and
`pipewire-pulse`, which the Sound page talks to; without them the pages say
what is missing. It recommends `mfruitos-session` 0.10 as well, whose
`mfruitos-displays.service` puts the screens back at login as the Display page
kept them.

## Tests

- The build's tests, above (`ctest`).
- `tests/test_settings.py`: the files the build installs and lints, the
  pages and their glyphs, the desktop file.
- `tests/session/run.sh` (CI): installed on Raspberry Pi OS Lite and run in
  the mFruit OS session in labwc, where keys typed with `wtype` search,
  open a page and go back (`tests/test_session_dpkg.py`).
- `tests/device/settings.sh`: on a Pi, with you at the screen.
- `tests/device/wifi.sh`: the Wi-Fi page on a Pi, with you at the screen:
  Wi-Fi off and on, joining a network, the Wi-Fi country.
- `tests/device/bluetooth.sh`: the Bluetooth page on a Pi, with you at the
  screen: Bluetooth off and on, pairing a real keyboard, disconnecting,
  connecting and forgetting it, and sound on Bluetooth headphones.
- `tests/device/sound.sh`: the Sound page on a Pi, with you at the screen:
  choosing an output and hearing it there, the volume and muting.
- `tests/device/display.sh`: the Display page on a Pi, with you at the screen:
  the scale, a resolution that goes back by itself and one that is kept, a
  rotation, and all of it still there after logging out and in.
