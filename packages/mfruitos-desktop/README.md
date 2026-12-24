# mfruitos-desktop

The whole mFruit OS desktop, in one package to install. It holds four files
of its own; the rest is what it depends on.

| Brings | What |
|---|---|
| `mfruitos-greeter` (0.2 or later), `mfruitos-session`, `mfruitos-shell` (0.5 or later), `mfruitos-desktop-theme` (0.3 or later, which draws the file manager's, Processing's and Command's icons) | The login screen, the session (labwc) and the shell, and the look of other apps |
| `libspa-0.2-bluetooth` | Sound over Bluetooth: PipeWire only suggests it, and without it headphones and speakers pair but play nothing |
| `pipewire-pulse`, `wireplumber`, `upower`, `gsettings-desktop-schemas`, `libnotify-bin` | What the shell reads and changes: the sound, the battery, Dark Mode's settings; and `notify-send` |
| `xwayland` | For apps that only speak X11, such as Thonny |
| `chromium`, `pcmanfm` | The web browser and the file manager, from Raspberry Pi's archive on Raspberry Pi OS |

The shell only recommends the services. The image installs packages without
their recommendations, to stay small, so this package names them.

| Installs | What |
|---|---|
| `/usr/share/mfruitos/applications/pcmanfm-desktop-pref.desktop` | Hides PCManFM's Desktop Preferences, for the desktop PCManFM draws with `--desktop`, which mFruit OS does not use. The shell reads this folder after `~/.local/share/applications/` and before `/usr/share/applications/` (see [desktop/shell/README.md](../../desktop/shell/README.md)), so a person's own copy brings it back. |
| `/usr/share/mfruitos/applications/htop.desktop`, `zutty.desktop` | htop shows as **Processing** and Zutty as **Command**, with the mFruit icon theme's drawings for `htop` and `zutty`. Each has `TryExec`, so it shows only when its app is installed; their old names still find them in search. |
| `/usr/lib/NetworkManager/conf.d/mfruitos-wifi-powersave.conf` | Wi-Fi power saving off (`wifi.powersave=2`): with it on, access points can drop a Raspberry Pi every few minutes. A connection's own setting still comes first; a file in `/etc/NetworkManager/conf.d/` with `wifi.powersave=3` turns it back on for all. |

The image does not install it yet: it installs the packages released to the
archive, so it gets this one after its first release. On Raspberry Pi OS
Lite with the mFruit OS archive (see [docs/convert.md](../../docs/convert.md)),
`sudo apt install mfruitos-desktop` and a reboot bring up the login screen.

## Tests

- `tests/test_desktop.py`: what it depends on, and its files.
- `tests/session/run.sh` (CI): installed with apt on Raspberry Pi OS Lite,
  from Raspberry Pi's archive for Chromium and PCManFM. Both are on the home
  screen and Desktop Preferences is not; search starts the file manager, and
  its window shows in the dock. Chromium does not start in the container,
  which gives it no sandbox: `tests/device/session.sh` starts it on a Pi.
