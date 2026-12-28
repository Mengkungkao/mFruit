# mfruitos-shell

The mFruit OS shell: the background, the status bar, the dock, the home
screen, search, the app switcher, Control Centre and notifications (the
session's `org.freedesktop.Notifications` server). Its code
is in [desktop/shell](../../desktop/shell/README.md) and `desktop/common`;
`shell/` and `common/` here are links to them, and `MFruit/` a link to the MFruit module, which the build's
`qmllint` needs (the package does not install it: `mfruitos-theme` does).

| Installs | What |
|---|---|
| `/usr/share/mfruitos-shell/` | The shell's QML |
| `/usr/lib/<multiarch>/qt6/qml/MFruit/Shell/` | The `MFruit.Shell` QML module (C++): the apps, their windows, the dock's list, the network, Bluetooth, volume and power for the status bar and Control Centre, Dark Mode, logging out and shutting down, the home screen's layout, search, the notification server, and the shell's D-Bus service |
| `/usr/bin/mfruit-shell` | The launcher: Qt's `qml` tool on Wayland |
| `/usr/lib/systemd/user/mfruit-shell.service` | The systemd user service, `Restart=on-failure`, started by `mfruitos-session.target` |
| `/etc/xdg/mfruitos/shell.conf` | The dock's pinned apps (a conffile) |
| `/etc/xdg/mfruitos/home.json` | The home screen's first folders (a conffile) |

The build is CMake's (`debian/rules`), so the package is
`Architecture: any`. It depends on `mfruitos-theme` 0.12 (for the accent
colours), LayerShellQt's QML module (`qml6-module-org-kde-layershell`),
and the Qt Quick modules and Wayland platform it uses. It recommends what the
status bar reads that Raspberry Pi OS Lite may not have: UPower and a sound
server (PipeWire with `pipewire-pulse` and WirePlumber); GNOME's GSettings
schemas, which say how the desktop looks; and `mfruitos-desktop-theme`, for its
icons, its wallpapers and a GTK and labwc theme for each accent.
NetworkManager and BlueZ come with Raspberry Pi OS; the status bar leaves out
what is missing. It suggests `libnotify-bin`, for `notify-send`.

## Tests

- The build runs `tst_apps` (desktop files, `Exec` lines, matching windows
  to apps, mFruit OS's folder of hidden entries), `tst_home` (the home screen's layout and search's matching),
  `tst_notifications` (the notification server), `tst_controls` (Dark Mode's
  GSettings and labwc theme, the switcher's order, the rfkill request that
  unblocks Bluetooth), `tst_screensound` (when a screen's sound on HDMI is
  brought back), `tst_speakersound` (when a Bluetooth speaker's sound is
  connected), `tst_volume` (choosing the output and the microphone), the Qt Quick tests of
  the home screen and its folders, search, the switcher, Control Centre and Notification
  Centre, and `qmllint` on every QML file, and fails on any warning.
- `tests/test_shell.py`: how the pieces fit: the QML files installed and
  linted, the protocol and its licence, the pinned apps, the glyphs, no
  polling, the layers and keyboards of the surfaces, and labwc's keys
  calling the shell's D-Bus methods.
- `tests/test_session.py`: the service file.
- `tests/session/run.sh` (CI): in a real labwc on Raspberry Pi OS Lite, the
  four layer-shell surfaces and their exclusive zones, an app maximised from
  under the bar to the bottom edge over the dock, made a plain window with
  the dock beside and under it, the dock showing it running, the status bar
  following stand-in NetworkManager, UPower and BlueZ services, PulseAudio
  and a low-voltage alarm, the home screen and search (the Super key, typing
  and Return start an app, timed), `notify-send` showing a banner and
  Notification Centre listing it, Alt+Tab switching between two windows and
  Super+Tab's switcher staying open and closing one, Control Centre turning
  the stand-in Wi-Fi and Bluetooth off and on, unblocking Bluetooth that
  rfkill blocks, and choosing the output and the microphone, Dark Mode reaching GSettings, labwc's title bars and the
  shell, Do Not Disturb holding banners back, Chromium and the file manager
  on the home screen and the file manager started from search, the screen
  turned off and on (the shell draws nothing on Qt's stand-in screen, and
  draws its surfaces once when the screen is back), and the shell killed and
  started again with the app still running.
- `tests/device/session.sh`: the same on a Pi with a screen.
