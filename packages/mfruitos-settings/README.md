# mfruitos-settings

The mFruit OS Settings app. Its code is in
[desktop/settings](../../desktop/settings/README.md); `settings/` here is a
link to it, `common/` a link to what it shares with the shell and mFruit Store,
and `MFruit/` a link to the MFruit module, which the build's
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
the Sound page against a PulseAudio of the tests' own, the Display page
against a Wayland compositor of the tests' own and the real `kanshi`, and the
Appearance page against GNOME's settings in memory, the Date & Time page
against both, the Raspberry Pi page against `mfruitos-system`'s, the
Software Update page against a stand-in for PackageKit, and the About page
against `mfruitos-system`'s and files of the tests' own (so the
build needs `dbus-daemon`, `python3-dbusmock`, `pulseaudio`,
`pulseaudio-utils` and `kanshi`, unless `nocheck`). It
depends on `mfruitos-theme` 0.12, for the accent colours, on `tzdata` for the
lists of Wi-Fi countries and time zones, on `qt6-svg-plugins` to show the wallpapers, and
on the Qt Quick modules and Wayland platform it uses. It recommends
`network-manager`, which the Wi-Fi page drives, and `mfruitos-system`, which
sets the Wi-Fi country, the time zone, the clock, the Raspberry Pi's
interfaces, how it starts and its name, asks the firmware about power and
heat, and lets an administrator install updates without a password (0.6), `mfruitos-greeter` 0.6, which logs in
automatically, `mfruitos-system` 0.15, which keeps the passcode, `bluez`, which the Bluetooth page drives, `packagekit`, which
finds and installs updates, and `pipewire-pulse`, which the Sound page talks
to; without them the pages say what is missing. It recommends `mfruitos-session` 0.10 as well, whose
`mfruitos-displays.service` puts the screens back at login as the Display page
kept them; `mfruitos-shell` 0.19, which applies what the Appearance page
chooses and writes the time as the Date & Time page says, `mfruitos-desktop-theme` 0.5, which has the wallpapers and the themes
for every accent, and `qt6-image-formats-plugins`, for WebP and TIFF pictures.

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
- `tests/device/appearance.sh`: the Appearance page on a Pi, with you at the
  screen: light and dark, an accent, a drawing and a photo of your own, what
  the graphics chip draws of them, and all of it still there after logging
  out and in.
- `tests/device/datetime.sh`: the Date & Time page on a Pi, with you at the
  screen: another time zone, 12 and 24 hours, and the clock set by hand and
  by the network, with the status bar following.
- `tests/device/raspberry-pi.sh`: the Raspberry Pi page on a Pi, with you at
  the screen: I2C, VNC and automatic login, and a restart from the page.
- `tests/device/software-update.sh`: the Software Update page on a Pi, with
  you at the screen: it installs every update there is, and restarts.
- `tests/device/about.sh`: the About page on a Pi, with you at the screen:
  what it says of the Pi, and another name and the old one back.
